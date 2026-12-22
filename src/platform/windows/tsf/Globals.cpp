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

// Best-effort: make Suborno the user's default input method so a newly
// started app thread begins on the Suborno profile even in per-app
// input-method mode. ActivateProfile(TF_IPPMF_FORSESSION) alone does not
// reach a thread that per-app mode starts on the default input method, and
// WM_INPUTLANGCHANGEREQUEST cannot name this TIP: a text service has no HKL
// (TF_INPUTPROCESSORPROFILE::hkl is NULL, Microsoft Learn) and its
// hklSubstitute is the plain US layout, so posting that HKL selects the US
// keyboard, not Suborno (CI per-app Notepad typed Roman "bangla").
// Microsoft Learn (InstallLayoutOrTip) documents the way: call
// InstallLayoutOrTip with ILOT_DEFPROFILE (0x00000002, "sets the specified
// layout or tip as a default item"; not in a public header, defined below)
// and a psz in the documented text-service format
// "0x<LangID>:{CLSID}{ProfileGUID}" -- note the 0x prefix in every example
// on that page. SetDefaultLayoutOrTip (same input.dll) is then called as
// well, matching Mozc's SetDefault sequence. There is no import library,
// so both are resolved with LoadLibrary/GetProcAddress; input.dll is
// loaded by full System32 path, as that page warns loading the wrong DLL
// compromises the application (DLL search order). Bangla/English stays an
// internal mode, so defaulting to Suborno does not force Bangla typing.
// Returns true when Suborno already is, or Windows accepted it as, the
// default; activation callers may ignore it, app startup verifies it.
//
// This runs on every foreground change while Bangla mode is on, so it must
// be a no-op once Suborno already is the default: InstallLayoutOrTip
// rewrites the user's whole input-method configuration, and doing that on
// every focus change can lose changes other processes just made (the
// asynchronous behaviour Keyman's Windows layout-registration notes warn
// about). EnumEnabledLayoutOrTip (same input.dll, formerly documented on
// MSDN) reports the enabled items and which one is the default
// (LOT_DEFAULT); only rewrite when Suborno is not already that default.
constexpr DWORD kIlotDefProfile = 0x00000002;

HMODULE LoadSystem32Library(const wchar_t *fileName) noexcept {
  std::array<wchar_t, MAX_PATH> systemDirectory{};
  const UINT length =
      GetSystemDirectoryW(systemDirectory.data(), static_cast<UINT>(systemDirectory.size()));
  if (length == 0 || length >= systemDirectory.size()) {
    return nullptr;
  }
  std::wstring path(systemDirectory.data(), length);
  path += L"\\";
  path += fileName;
  return LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

struct LayoutOrTipProfile {
  DWORD dwProfileType;
  LANGID langid;
  CLSID clsid;
  GUID guidProfile;
  GUID catid;
  DWORD dwSubstituteLayout;
  DWORD dwFlags;
  WCHAR szId[MAX_PATH];
};

bool SubornoIsAlreadyDefaultTip(HMODULE inputDll) noexcept {
  using EnumEnabledFn = UINT(WINAPI *)(LPCWSTR, LPCWSTR, LPCWSTR, LayoutOrTipProfile *, UINT);
  const auto enumEnabled =
      reinterpret_cast<EnumEnabledFn>(GetProcAddress(inputDll, "EnumEnabledLayoutOrTip"));
  if (enumEnabled == nullptr) {
    return false;
  }
  const UINT count = enumEnabled(nullptr, nullptr, nullptr, nullptr, 0);
  if (count == 0 || count > 256) {
    return false;
  }
  std::vector<LayoutOrTipProfile> profiles(count);
  const UINT copied = enumEnabled(nullptr, nullptr, nullptr, profiles.data(), count);
  constexpr DWORD kLotDefault = 0x0001;
  constexpr DWORD kLotDisabled = 0x0002;
  for (UINT i = 0; i < copied && i < count; ++i) {
    const LayoutOrTipProfile &profile = profiles[i];
    if (IsEqualCLSID(profile.clsid, SubornoTSFCLSID) &&
        IsEqualGUID(profile.guidProfile, GuidProfileSuborno) &&
        profile.langid == TEXTSERVICE_LANGID && (profile.dwFlags & kLotDefault) != 0 &&
        (profile.dwFlags & kLotDisabled) == 0) {
      return true;
    }
  }
  return false;
}

} // namespace

bool EnsureSubornoIsDefaultTip() noexcept {
  using LayoutOrTipFn = BOOL(WINAPI *)(LPCWSTR, DWORD);
  const HMODULE inputDll = LoadSystem32Library(L"input.dll");
  if (inputDll == nullptr) {
    return false;
  }
  bool isDefault = SubornoIsAlreadyDefaultTip(inputDll);
  if (!isDefault) {
    const auto installLayoutOrTip =
        reinterpret_cast<LayoutOrTipFn>(GetProcAddress(inputDll, "InstallLayoutOrTip"));
    const auto setDefaultLayoutOrTip =
        reinterpret_cast<LayoutOrTipFn>(GetProcAddress(inputDll, "SetDefaultLayoutOrTip"));
    if (installLayoutOrTip != nullptr && setDefaultLayoutOrTip != nullptr) {
      std::array<wchar_t, 64> clsidText{};
      std::array<wchar_t, 64> profileText{};
      if (StringFromGUID2(SubornoTSFCLSID, clsidText.data(), static_cast<int>(clsidText.size())) >
              0 &&
          StringFromGUID2(GuidProfileSuborno, profileText.data(),
                          static_cast<int>(profileText.size())) > 0) {
        std::array<wchar_t, 160> tip{};
        const int written = _snwprintf_s(tip.data(), tip.size(), _TRUNCATE, L"0x%04X:%s%s",
                                         TEXTSERVICE_LANGID, clsidText.data(), profileText.data());
        // ILOT_DEFPROFILE enables the TIP and sets it as the default item;
        // SetDefaultLayoutOrTip then confirms the same default. A failure
        // leaves the previous default untouched and the next focus change
        // or app startup retries.
        if (written > 0 && installLayoutOrTip(tip.data(), kIlotDefProfile) != FALSE) {
          isDefault = setDefaultLayoutOrTip(tip.data(), 0) != FALSE;
        }
      }
    }
  }
  FreeLibrary(inputDll);
  return isDefault;
}

namespace {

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
    (void)EnsureSubornoIsDefaultTip();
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
