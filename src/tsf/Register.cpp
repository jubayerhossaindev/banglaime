// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Register.cpp (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Private.h"
#include "Globals.h"
#include "Define.h"
#include "RegKey.h"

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
  const wchar_t* description;
};

// One TSF profile is registered under the existing English (United States)
// language. Borno, Avro, Khipro, National and Probhat are internal Suborno
// layouts, not separate Windows input profiles.
constexpr std::array<ProfileItem, 1> kProfileItems = {{
    {&GuidProfileBornoPhonetic, L"Suborno IME"},
}};

// Remove profiles created by older Suborno versions. Keeping their GUIDs
// stable here lets an in-place upgrade clean the old five-entry language list.
constexpr std::array<const GUID*, 4> kLegacyProfileGuids = {{
    &GuidProfileAvroPhonetic,
    &GuidProfileKhipro,
    &GuidProfileNational,
    &GuidProfileProbhat,
}};

bool IsLegacySubornoProfile(REFGUID guidProfile) {
  for (const GUID* legacyGuid : kLegacyProfileGuids) {
    if (IsEqualGUID(guidProfile, *legacyGuid)) return true;
  }
  return false;
}

HRESULT UnregisterLegacyProfiles(ITfInputProcessorProfileMgr* profileManager) {
  if (!profileManager) return E_INVALIDARG;

  IEnumTfInputProcessorProfiles* enumerator = nullptr;
  HRESULT result = profileManager->EnumProfiles(TEXTSERVICE_LANGID, &enumerator);
  if (FAILED(result) || !enumerator) return FAILED(result) ? result : E_NOINTERFACE;

  std::array<GUID, kLegacyProfileGuids.size()> registeredLegacyProfiles{};
  size_t registeredLegacyCount = 0;
  TF_INPUTPROCESSORPROFILE profile{};
  ULONG fetched = 0;

  while ((result = enumerator->Next(1, &profile, &fetched)) == S_OK && fetched == 1) {
    if (IsEqualCLSID(profile.clsid, SubornoTSFCLSID) &&
        IsLegacySubornoProfile(profile.guidProfile) &&
        registeredLegacyCount < registeredLegacyProfiles.size()) {
      registeredLegacyProfiles[registeredLegacyCount++] = profile.guidProfile;
    }
    fetched = 0;
  }
  enumerator->Release();
  if (FAILED(result)) return result;

  for (size_t index = 0; index < registeredLegacyCount; ++index) {
    result = profileManager->UnregisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, registeredLegacyProfiles[index], 0);
    if (FAILED(result)) return result;
  }
  return S_OK;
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
  const size_t iconLength = hasIcon ? static_cast<size_t>(iconLen) : 0;

  HKL hklUS = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (!hklUS) {
    pProfiles->Release();
    pMgr->Release();
    return FALSE;
  }

  const auto& item = kProfileItems.front();
  size_t descriptionLength = 0;
  if (FAILED(StringCchLengthW(item.description, STRSAFE_MAX_CCH, &descriptionLength))) {
    pProfiles->Release();
    pMgr->Release();
    return FALSE;
  }

  hr = pMgr->RegisterProfile(
      SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, item.description,
      static_cast<ULONG>(descriptionLength), hasIcon ? iconFile : L"",
      static_cast<ULONG>(iconLength), 0, hklUS, 0, TRUE, 0);
  if (SUCCEEDED(hr)) {
    hr = pProfiles->EnableLanguageProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, TRUE);
  }
  if (SUCCEEDED(hr)) {
    hr = UnregisterLegacyProfiles(pMgr);
  }

  if (FAILED(hr)) {
    pMgr->UnregisterProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, 0);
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
  for (const GUID* legacyGuid : kLegacyProfileGuids) {
    pMgr->UnregisterProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *legacyGuid, 0);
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
