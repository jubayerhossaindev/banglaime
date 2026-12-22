// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Globals.h"

#include <initguid.h>
#include <msctf.h>
#include <objbase.h>
#include <shlobj.h>

#include <array>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace suborno::tsf {

HINSTANCE g_dllInstance = nullptr;
// Starts at -1: the first DllAddRef brings the count to zero, which the
// server treats as "no live objects yet" rather than "unloadable".
std::atomic<LONG> g_dllRefCount{-1};
CRITICAL_SECTION g_cs{};
UINT g_wmSettingsChanged = 0;

std::atomic<bool> g_isImeEnabled{true};
std::atomic<bool> g_phoneticCorrection{true};
std::atomic<DWORD> g_typingStyle{0};
std::atomic<DWORD> g_currentLayout{static_cast<DWORD>(suborno::engine::LayoutId::BornoPhonetic)};

namespace {

// All profile/item GUIDs share one family prefix and differ only in the
// final byte, so they are minted from that byte instead of being spelled
// out field by field.
constexpr GUID FamilyGuid(unsigned char tag) noexcept {
  return GUID{0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, tag}};
}

constexpr DWORD kActivateFlags =
    TF_IPPMF_ENABLEPROFILE | TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;

// Balances one CoInitializeEx call. A thread already in another apartment
// mode (RPC_E_CHANGED_MODE) is usable as-is but must not be uninitialized
// here; any other failure is reported to the caller unchanged.
class ComApartment {
public:
  ComApartment() noexcept
      : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)),
        owned_(result_ == S_OK || result_ == S_FALSE) {}
  ~ComApartment() {
    if (owned_) {
      CoUninitialize();
    }
  }
  ComApartment(const ComApartment &) = delete;
  ComApartment &operator=(const ComApartment &) = delete;

  [[nodiscard]] bool usable() const noexcept {
    return owned_ || result_ == RPC_E_CHANGED_MODE;
  }
  [[nodiscard]] HRESULT result() const noexcept {
    return result_;
  }

private:
  HRESULT result_;
  bool owned_;
};

struct ProfileMgrDeleter {
  void operator()(ITfInputProcessorProfileMgr *mgr) const noexcept {
    if (mgr != nullptr) {
      mgr->Release();
    }
  }
};
using ProfileMgrPtr = std::unique_ptr<ITfInputProcessorProfileMgr, ProfileMgrDeleter>;

// Create the TSF profile manager. A success code with no object back is
// treated as E_UNEXPECTED, matching what callers have always observed.
HRESULT CreateProfileMgr(ProfileMgrPtr &out) noexcept {
  ITfInputProcessorProfileMgr *raw = nullptr;
  const HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfileMgr, reinterpret_cast<void **>(&raw));
  out.reset(raw);
  if (SUCCEEDED(hr) && out == nullptr) {
    return E_UNEXPECTED;
  }
  return hr;
}

// Best-effort: ask the foreground window to switch to the Suborno profile.
// ActivateProfile(TF_IPPMF_FORSESSION) alone does not change the input
// method of an already-running foreground app in per-app input-method mode;
// WM_INPUTLANGCHANGEREQUEST is the documented way to request the switch in
// that window's thread (Microsoft Learn: it is posted to the window with
// the focus, and DefWindowProc activates the new input locale). Failures
// here must not fail the activation itself: the session profile is already
// active and the next focus change retries.
void RequestForegroundProfileActivation(ITfInputProcessorProfileMgr *manager) noexcept {
  // TF_INPUTPROCESSORPROFILE::hkl is NULL for a text service (Microsoft
  // Learn); the handle that identifies the profile to the legacy input
  // locale machinery is hklSubstitute, the US keyboard layout this profile
  // was registered with. Reading .hkl here made this function return
  // before posting anything, so per-app threads kept the US keyboard
  // (Explorer rename typed Bangla because that thread already had the
  // profile, while Notepad/WordPad/Chrome stayed Roman).
  HKL profileHkl = nullptr;
  TF_INPUTPROCESSORPROFILE activeProfile{};
  if (manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile) == S_OK &&
      IsEqualCLSID(activeProfile.clsid, SubornoTSFCLSID) &&
      IsEqualGUID(activeProfile.guidProfile, GuidProfileSuborno)) {
    profileHkl = activeProfile.hklSubstitute;
  }
  if (profileHkl == nullptr) {
    TF_INPUTPROCESSORPROFILE profile{};
    if (SUCCEEDED(manager->GetProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
                                      SubornoTSFCLSID, GuidProfileSuborno, nullptr, &profile))) {
      profileHkl = profile.hklSubstitute;
    }
  }
  if (profileHkl == nullptr) {
    return;
  }

  const HWND foreground = GetForegroundWindow();
  if (foreground == nullptr) {
    return;
  }
  DWORD foregroundProcessId = 0;
  const DWORD foregroundThreadId = GetWindowThreadProcessId(foreground, &foregroundProcessId);
  if (foregroundThreadId == 0 || foregroundProcessId == GetCurrentProcessId()) {
    return;
  }
  // No GetKeyboardLayout early-out: the substitute HKL is the plain US
  // layout, so it compares equal both when the US keyboard is active in
  // that thread (the case that needs the request) and when Suborno is.
  // Post to the focus window, as the system itself does; fall back to the
  // foreground window when the thread reports no focus window yet.
  HWND target = foreground;
  GUITHREADINFO threadInfo{};
  threadInfo.cbSize = sizeof(threadInfo);
  if (GetGUIThreadInfo(foregroundThreadId, &threadInfo) && threadInfo.hwndFocus != nullptr) {
    target = threadInfo.hwndFocus;
  }
  // Post, never send: a hung foreground app must not block the caller.
  PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(profileHkl));
}

bool IsRegularFile(const std::wstring &path) noexcept {
  const DWORD attrs = GetFileAttributesW(path.c_str());
  return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::optional<std::wstring> KnownFolder(int csidl) {
  std::array<wchar_t, MAX_PATH> buffer{};
  if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, 0, buffer.data()))) {
    return std::nullopt;
  }
  return std::wstring(buffer.data());
}

} // namespace

// {7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}
const CLSID SubornoTSFCLSID = {
    0x7e4a2d19, 0x5b3c, 0x489f, {0x9a, 0x14, 0xc2, 0xe8, 0xf1, 0xa0, 0x7b, 0x32}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501} — the single registered profile.
const GUID GuidProfileSuborno = FamilyGuid(0x01);
// Legacy per-layout profiles (...E502-...E505): cleanup only, never
// registered or activated. See Register.cpp.
const GUID GuidProfileAvroPhonetic = FamilyGuid(0x02);
const GUID GuidProfileKhipro = FamilyGuid(0x03);
const GUID GuidProfileNational = FamilyGuid(0x04);
const GUID GuidProfileProbhat = FamilyGuid(0x05);
const GUID GuidToggleImePreserveKey = FamilyGuid(0x10);
const GUID GuidLangBarIMEMode = FamilyGuid(0x11);
const GUID GuidDisplayAttributeInput = FamilyGuid(0x12);
const GUID GuidDisplayAttributeConverted = FamilyGuid(0x13);

HRESULT ActivateLayoutProfile(suborno::engine::LayoutId /*layout*/,
                              bool requestForegroundActivation,
                              bool refreshIfAlreadyActive) noexcept {
  // Single-profile design: every internal layout uses GuidProfileSuborno.
  // The layout argument is kept for call-site clarity; the TSF instance reads
  // the selected layout from the per-user registry settings on activation.
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }

  ProfileMgrPtr manager;
  HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }

  if (refreshIfAlreadyActive) {
    // Single-profile layout switch: the profile GUID does not change, so a
    // plain ActivateProfile does not re-fire OnActivated in running apps
    // and their TSF instances keep converting with the previous layout
    // (seen in WordPad: Khipro selected, previous phonetic layout typed).
    // Cycle the session profile so every instance is recreated and reads
    // the new CurrentLayout. Best-effort: if deactivation fails, the
    // ActivateProfile below still leaves the profile active.
    TF_INPUTPROCESSORPROFILE activeProfile{};
    if (manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile) == S_OK &&
        IsEqualCLSID(activeProfile.clsid, SubornoTSFCLSID) &&
        IsEqualGUID(activeProfile.guidProfile, GuidProfileSuborno)) {
      manager->DeactivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID, SubornoTSFCLSID,
                                 GuidProfileSuborno, nullptr, TF_IPPMF_FORSESSION);
    }
  }

  hr = manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID, SubornoTSFCLSID,
                                GuidProfileSuborno, nullptr, kActivateFlags);
  if (SUCCEEDED(hr) && requestForegroundActivation) {
    RequestForegroundProfileActivation(manager.get());
  }
  return hr;
}

HRESULT RefreshActiveSubornoProfile() noexcept {
  const ComApartment com;
  if (!com.usable()) {
    return com.result();
  }

  ProfileMgrPtr manager;
  HRESULT hr = CreateProfileMgr(manager);
  if (FAILED(hr)) {
    return hr;
  }

  TF_INPUTPROCESSORPROFILE active{};
  hr = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
  if (hr != S_OK) {
    return hr;
  }
  // Another input method, or Suborno under another language: leave the
  // session exactly as it is.
  if (IsEqualCLSID(active.clsid, SubornoTSFCLSID) == FALSE || active.langid != TEXTSERVICE_LANGID) {
    return S_FALSE;
  }

  // Snapshot the identity before cycling; deactivation may rewrite the
  // profile record the values came from.
  const LANGID langid = active.langid;
  const CLSID clsid = active.clsid;
  const GUID profileGuid = active.guidProfile;

  hr = manager->DeactivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, langid, clsid, profileGuid,
                                  nullptr, TF_IPPMF_FORSESSION);
  if (FAILED(hr)) {
    return hr;
  }

  // Always come back on the single profile, even if the outgoing active
  // profile was a legacy per-layout GUID from an old install.
  const HRESULT activated = manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, langid, clsid,
                                                     GuidProfileSuborno, nullptr, kActivateFlags);
  if (SUCCEEDED(activated)) {
    return S_OK;
  }
  // Best effort: one more attempt so a failed refresh does not strand the
  // user with their Suborno profile switched off. The first failure is
  // still the one reported.
  manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, langid, clsid, GuidProfileSuborno,
                           nullptr, kActivateFlags);
  return activated;
}

bool CLSIDToString(REFGUID refGUID, wchar_t *pchA, size_t cchMax) {
  if (pchA == nullptr || cchMax < CLSID_STRLEN + 1) {
    return false;
  }
  return StringFromGUID2(refGUID, pchA, static_cast<int>(cchMax)) > 0;
}

std::wstring GetModuleDirectory(HINSTANCE hInst) {
  std::array<wchar_t, MAX_PATH> path{};
  const DWORD length = GetModuleFileNameW(hInst, path.data(), static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size()) {
    return {};
  }
  std::wstring directory(path.data(), length);
  if (const size_t slash = directory.find_last_of(L"\\/"); slash != std::wstring::npos) {
    directory.resize(slash);
  }
  return directory;
}

std::wstring ResolveAssetPath(HINSTANCE hInst, const wchar_t *relativeSubPath) {
  if (relativeSubPath == nullptr) {
    return {};
  }

  // Search order is part of the behavior: a per-user override wins over the
  // installed copy, which wins over the machine-wide folder.
  std::vector<std::wstring> candidates;
  if (const auto appData = KnownFolder(CSIDL_APPDATA)) {
    candidates.push_back(*appData + L"\\Suborno\\" + relativeSubPath);
  }
  if (const std::wstring moduleDir = GetModuleDirectory(hInst); !moduleDir.empty()) {
    candidates.push_back(moduleDir + L"\\assets\\" + relativeSubPath);
    candidates.push_back(moduleDir + L"\\" + relativeSubPath);
  }
  if (const auto programData = KnownFolder(CSIDL_COMMON_APPDATA)) {
    candidates.push_back(*programData + L"\\Suborno\\" + relativeSubPath);
  }

  for (const std::wstring &candidate : candidates) {
    if (IsRegularFile(candidate)) {
      return candidate;
    }
  }
  return {};
}

} // namespace suborno::tsf
