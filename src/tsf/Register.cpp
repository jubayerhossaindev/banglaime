// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Register.cpp (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Private.h"
#include "Globals.h"
#include "Define.h"
#include "RegKey.h"
#include "SettingsStore.h"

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

constexpr std::array<const GUID*, 4> kLegacyProfileGuids = {{
    &GuidLegacyProfileAvroPhonetic,
    &GuidLegacyProfileKhipro,
    &GuidLegacyProfileNational,
    &GuidLegacyProfileProbhat,
}};

void UnregisterLegacyProfiles(ITfInputProcessorProfileMgr* profileManager) {
  if (!profileManager) return;
  for (const GUID* legacyGuid : kLegacyProfileGuids) {
    if (legacyGuid) {
      profileManager->UnregisterProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *legacyGuid, 0);
    }
  }
}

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
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr) || !profileManager) return FALSE;

  ITfInputProcessorProfiles* profiles = nullptr;
  hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || !profiles) {
    profileManager->Release();
    return FALSE;
  }

  wchar_t iconFile[MAX_PATH] = {};
  const DWORD iconLength = GetModuleFileNameW(g_dllInstance, iconFile, ARRAYSIZE(iconFile));
  const bool hasIcon = iconLength > 0 && iconLength < ARRAYSIZE(iconFile);
  constexpr wchar_t kProfileDescription[] = L"Suborno";

  hr = profileManager->RegisterProfile(
      SubornoTSFCLSID, TEXTSERVICE_LANGID, GuidProfileSuborno,
      kProfileDescription, static_cast<ULONG>(ARRAYSIZE(kProfileDescription) - 1),
      hasIcon ? iconFile : L"", hasIcon ? static_cast<ULONG>(iconLength) : 0,
      0, nullptr, 0, TRUE, 0);

  if (SUCCEEDED(hr)) {
    hr = profiles->EnableLanguageProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, GuidProfileSuborno, TRUE);
  }

  if (SUCCEEDED(hr)) {
    // Migrate older releases that exposed each keyboard layout as a separate
    // Windows input profile. Layout selection now lives inside Suborno.
    UnregisterLegacyProfiles(profileManager);
  } else {
    profileManager->UnregisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, GuidProfileSuborno, 0);
  }

  profiles->Release();
  profileManager->Release();
  return SUCCEEDED(hr) ? TRUE : FALSE;
}

void UnregisterProfiles() {
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  const HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr) || !profileManager) return;

  profileManager->UnregisterProfile(
      SubornoTSFCLSID, TEXTSERVICE_LANGID, GuidProfileSuborno, 0);
  UnregisterLegacyProfiles(profileManager);
  profileManager->Release();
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
