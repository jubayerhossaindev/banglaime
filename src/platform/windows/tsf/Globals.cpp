// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Globals.h"
#include <initguid.h>

#include <msctf.h>
#include <objbase.h>
#include <shlobj.h>

namespace suborno::tsf {

HINSTANCE g_dllInstance = nullptr;
std::atomic<LONG> g_dllRefCount{-1};
CRITICAL_SECTION g_cs{};
UINT g_wmSettingsChanged = 0;

std::atomic<bool> g_isImeEnabled{true};
std::atomic<bool> g_phoneticCorrection{true};
std::atomic<DWORD> g_typingStyle{0};
std::atomic<DWORD> g_currentLayout{static_cast<DWORD>(suborno::engine::LayoutId::BornoPhonetic)};

// {7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}
const CLSID SubornoTSFCLSID = {
    0x7e4a2d19, 0x5b3c, 0x489f, {0x9a, 0x14, 0xc2, 0xe8, 0xf1, 0xa0, 0x7b, 0x32}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}
const GUID GuidProfileSuborno = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x01}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}
const GUID GuidProfileAvroPhonetic = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x02}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}
const GUID GuidProfileKhipro = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x03}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}
const GUID GuidProfileNational = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x04}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}
const GUID GuidProfileProbhat = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x05}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E510}
const GUID GuidToggleImePreserveKey = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x10}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E511}
const GUID GuidLangBarIMEMode = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x11}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E512}
const GUID GuidDisplayAttributeInput = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x12}};

// {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E513}
const GUID GuidDisplayAttributeConverted = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x13}};

HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout) noexcept {
  const GUID *profile = nullptr;
  using suborno::engine::LayoutId;
  switch (layout) {
  case LayoutId::BornoPhonetic:
    profile = &GuidProfileSuborno;
    break;
  case LayoutId::AvroPhonetic:
    profile = &GuidProfileAvroPhonetic;
    break;
  case LayoutId::Khipro:
    profile = &GuidProfileKhipro;
    break;
  case LayoutId::National:
    profile = &GuidProfileNational;
    break;
  case LayoutId::Probhat:
    profile = &GuidProfileProbhat;
    break;
  default:
    return E_INVALIDARG;
  }

  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool ownsCom = comResult == S_OK || comResult == S_FALSE;
  if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE)
    return comResult;

  ITfInputProcessorProfileMgr *manager = nullptr;
  HRESULT result =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfileMgr, reinterpret_cast<void **>(&manager));
  if (SUCCEEDED(result) && manager == nullptr)
    result = E_UNEXPECTED;
  if (SUCCEEDED(result)) {
    constexpr DWORD flags =
        TF_IPPMF_ENABLEPROFILE | TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
    result = manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
                                      SubornoTSFCLSID, *profile, nullptr, flags);
  }
  if (manager != nullptr)
    manager->Release();
  if (ownsCom)
    CoUninitialize();
  return result;
}

// Refresh the currently active Suborno profile after the user edits a
// dictionary. Do not switch from another input method or change the selected
// Suborno layout; cycle only the active profile to recreate its TSF instance.
HRESULT RefreshActiveSubornoProfile() noexcept {
  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool ownsCom = comResult == S_OK || comResult == S_FALSE;
  if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE)
    return comResult;

  ITfInputProcessorProfileMgr *manager = nullptr;
  HRESULT result =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfileMgr, reinterpret_cast<void **>(&manager));
  if (SUCCEEDED(result) && manager == nullptr)
    result = E_UNEXPECTED;

  if (SUCCEEDED(result)) {
    TF_INPUTPROCESSORPROFILE activeProfile{};
    result = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
    if (result == S_OK) {
      if (!IsEqualCLSID(activeProfile.clsid, SubornoTSFCLSID) ||
          activeProfile.langid != TEXTSERVICE_LANGID) {
        result = S_FALSE;
      } else {
        constexpr DWORD activateFlags =
            TF_IPPMF_ENABLEPROFILE | TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE;
        constexpr DWORD deactivateFlags = TF_IPPMF_FORSESSION;

        const auto profileType = TF_PROFILETYPE_INPUTPROCESSOR;
        const auto langid = activeProfile.langid;
        const auto clsid = activeProfile.clsid;
        const auto profileGuid = activeProfile.guidProfile;
        const auto flags = deactivateFlags;
        result = manager->DeactivateProfile(
            profileType, langid, clsid, profileGuid, nullptr, flags);
        if (SUCCEEDED(result)) {
          const HRESULT activationResult = manager->ActivateProfile(
              TF_PROFILETYPE_INPUTPROCESSOR, activeProfile.langid, activeProfile.clsid,
              activeProfile.guidProfile, nullptr, activateFlags);
          if (FAILED(activationResult)) {
            // Make a best-effort recovery so a failed refresh does not leave
            // the user's active Suborno input profile disabled.
            manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, activeProfile.langid,
                                     activeProfile.clsid, activeProfile.guidProfile, nullptr,
                                     activateFlags);
            result = activationResult;
          } else {
            result = S_OK;
          }
        }
      }
    }
  }

  if (manager != nullptr)
    manager->Release();
  if (ownsCom)
    CoUninitialize();
  return result;
}

bool CLSIDToString(REFGUID refGUID, wchar_t *pchA, size_t cchMax) {
  if (!pchA || cchMax < CLSID_STRLEN + 1)
    return false;
  return StringFromGUID2(refGUID, pchA, static_cast<int>(cchMax)) > 0;
}

std::wstring GetModuleDirectory(HINSTANCE hInst) {
  wchar_t path[MAX_PATH] = {0};
  const DWORD len = GetModuleFileNameW(hInst, path, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return L"";
  std::wstring dir(path, len);
  const size_t slash = dir.find_last_of(L"\\/");
  if (slash != std::wstring::npos) {
    dir.resize(slash);
  }
  return dir;
}

static bool FileExists(const std::wstring &path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring ResolveAssetPath(HINSTANCE hInst, const wchar_t *relativeSubPath) {
  if (!relativeSubPath)
    return L"";

  // 1. User AppData override (%APPDATA%\Suborno\<rel>)
  wchar_t appData[MAX_PATH] = {0};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
    std::wstring p = std::wstring(appData) + L"\\Suborno\\" + relativeSubPath;
    if (FileExists(p))
      return p;
  }

  // 2. Installed Application Directory (<AppDir>\assets\<rel> or <AppDir>\<rel>)
  const std::wstring modDir = GetModuleDirectory(hInst);
  if (!modDir.empty()) {
    std::wstring p1 = modDir + L"\\assets\\" + relativeSubPath;
    if (FileExists(p1))
      return p1;
    std::wstring p2 = modDir + L"\\" + relativeSubPath;
    if (FileExists(p2))
      return p2;
  }

  // 3. ProgramData fallback (%ProgramData%\Suborno\<rel>)
  wchar_t progData[MAX_PATH] = {0};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, 0, progData))) {
    std::wstring p = std::wstring(progData) + L"\\Suborno\\" + relativeSubPath;
    if (FileExists(p))
      return p;
  }

  return L"";
}

} // namespace suborno::tsf
