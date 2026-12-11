// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Register.cpp (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Private.h"
#include "Globals.h"
#include "Define.h"
#include "RegKey.h"
#include "SettingsStore.h"

#include <algorithm>
#include <array>
#include <string>

namespace suborno::tsf {

namespace {

// Windows SDK category GUIDs are exported extern const objects, not constexpr values.
const std::array<GUID, 7> kSupportCategories = {
    GUID_TFCAT_TIP_KEYBOARD,
    GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
    GUID_TFCAT_TIPCAP_SECUREMODE,
    GUID_TFCAT_TIPCAP_COMLESS,
    GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
};

struct ProfileItem {
  const GUID* guid;
  const wchar_t* desc;
  DWORD layoutId;
};

constexpr std::array<ProfileItem, 5> kProfileItems = {{
    {&GuidProfileBornoPhonetic, L"Suborno - Borno Phonetic", 1},
    {&GuidProfileAvroPhonetic, L"Suborno - Avro Phonetic", 3},
    {&GuidProfileKhipro, L"Suborno - Khipro", 2},
    {&GuidProfileNational, L"Suborno - National (Jatiyo)", 5},
    {&GuidProfileProbhat, L"Suborno - Probhat", 6},
}};

}  // namespace

BOOL RegisterServer() {
  wchar_t clsidStr[CLSID_STRLEN + 1] = {};
  if (!CLSIDToString(SubornoTSFCLSID, clsidStr, ARRAYSIZE(clsidStr))) {
    return FALSE;
  }

  std::wstring keyPath = std::wstring(L"CLSID\\") + clsidStr;
  RegKey clsidKey;
  if (clsidKey.Create(HKEY_CLASSES_ROOT, keyPath.c_str(), KEY_WRITE) != ERROR_SUCCESS) {
    return FALSE;
  }
  if (clsidKey.SetString(nullptr, TEXTSERVICE_DESC) != ERROR_SUCCESS) {
    return FALSE;
  }

  RegKey inprocKey;
  if (inprocKey.Create(clsidKey.Get(), L"InProcServer32", KEY_WRITE) != ERROR_SUCCESS) {
    return FALSE;
  }

  wchar_t modulePath[MAX_PATH] = {};
  const DWORD len = GetModuleFileNameW(g_dllInstance, modulePath, ARRAYSIZE(modulePath));
  if (len == 0 || len >= ARRAYSIZE(modulePath)) {
    return FALSE;
  }
  if (inprocKey.SetString(nullptr, modulePath) != ERROR_SUCCESS) {
    return FALSE;
  }
  if (inprocKey.SetString(L"ThreadingModel", TEXTSERVICE_MODEL) != ERROR_SUCCESS) {
    return FALSE;
  }
  return TRUE;
}

void UnregisterServer() {
  wchar_t clsidStr[CLSID_STRLEN + 1] = {};
  if (!CLSIDToString(SubornoTSFCLSID, clsidStr, ARRAYSIZE(clsidStr))) {
    return;
  }
  const std::wstring keyPath = std::wstring(L"CLSID\\") + clsidStr;
  RegKey::RecurseDeleteKey(HKEY_CLASSES_ROOT, keyPath.c_str());
}

BOOL RegisterProfiles() {
  ITfInputProcessorProfileMgr* pMgr = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&pMgr));
  if (FAILED(hr) || !pMgr) {
    return FALSE;
  }

  ITfInputProcessorProfiles* pProfiles = nullptr;
  hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                        IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&pProfiles));
  if (FAILED(hr) || !pProfiles) {
    pMgr->Release();
    return FALSE;
  }

  wchar_t iconFile[MAX_PATH] = {};
  const DWORD iconLen = GetModuleFileNameW(g_dllInstance, iconFile, ARRAYSIZE(iconFile));
  const bool hasIcon = (iconLen > 0 && iconLen < ARRAYSIZE(iconFile));

  // TSF profile registration does not load or replace a Windows keyboard layout.
  const auto settings = SettingsStore::Load();

  auto isEnabled = [&](DWORD layoutId) {
    return std::any_of(settings.enabledLayouts.begin(), settings.enabledLayouts.end(),
                       [&](auto id) { return static_cast<DWORD>(id) == layoutId; });
  };

  size_t registeredCount = 0;
  for (const auto& item : kProfileItems) {
    size_t descLen = 0;
    if (FAILED(StringCchLengthW(item.desc, STRSAFE_MAX_CCH, &descLen))) {
      hr = E_FAIL;
      break;
    }

    hr = pMgr->RegisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, item.desc,
        static_cast<ULONG>(descLen), hasIcon ? iconFile : L"",
        hasIcon ? static_cast<ULONG>(iconLen) : 0, 0, nullptr, 0, TRUE, 0);
    if (FAILED(hr)) {
      break;
    }

    const BOOL show = isEnabled(item.layoutId) ? TRUE : FALSE;
    const HRESULT hrEnable =
        pProfiles->EnableLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, show);
    if (FAILED(hrEnable)) {
      // Non-fatal in non-interactive session 0 installers, keep registration valid
    }
    ++registeredCount;
  }

  if (FAILED(hr)) {
    for (size_t i = 0; i < registeredCount; ++i) {
      pMgr->UnregisterProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *kProfileItems[i].guid, 0);
    }
  }

  pProfiles->Release();
  pMgr->Release();
  return SUCCEEDED(hr) ? TRUE : FALSE;
}

void UnregisterProfiles() {
  ITfInputProcessorProfileMgr* pMgr = nullptr;
  const HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                      CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
                                      reinterpret_cast<void**>(&pMgr));
  if (FAILED(hr) || !pMgr) {
    return;
  }
  for (const auto& item : kProfileItems) {
    pMgr->UnregisterProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, 0);
  }
  pMgr->Release();
}

BOOL UpdateProfileRegistration(REFGUID guidProfile, BOOL enable) {
  ITfInputProcessorProfiles* pProfiles = nullptr;
  const HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                      CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfiles,
                                      reinterpret_cast<void**>(&pProfiles));
  if (FAILED(hr) || !pProfiles) {
    return FALSE;
  }
  const HRESULT hrEnable =
      pProfiles->EnableLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, guidProfile, enable);
  pProfiles->Release();
  return SUCCEEDED(hrEnable) ? TRUE : FALSE;
}

BOOL RegisterCategories() {
  ITfCategoryMgr* pCatMgr = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfCategoryMgr, reinterpret_cast<void**>(&pCatMgr));
  if (FAILED(hr) || !pCatMgr) {
    return FALSE;
  }

  size_t registeredCount = 0;
  for (const GUID& guid : kSupportCategories) {
    hr = pCatMgr->RegisterCategory(SubornoTSFCLSID, guid, SubornoTSFCLSID);
    if (FAILED(hr)) {
      for (size_t i = 0; i < registeredCount; ++i) {
        pCatMgr->UnregisterCategory(SubornoTSFCLSID, kSupportCategories[i], SubornoTSFCLSID);
      }
      pCatMgr->Release();
      return FALSE;
    }
    ++registeredCount;
  }

  pCatMgr->Release();
  return TRUE;
}

void UnregisterCategories() {
  ITfCategoryMgr* pCatMgr = nullptr;
  const HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_ITfCategoryMgr, reinterpret_cast<void**>(&pCatMgr));
  if (FAILED(hr) || !pCatMgr) {
    return;
  }
  for (const GUID& guid : kSupportCategories) {
    pCatMgr->UnregisterCategory(SubornoTSFCLSID, guid, SubornoTSFCLSID);
  }
  pCatMgr->Release();
}

}  // namespace suborno::tsf
