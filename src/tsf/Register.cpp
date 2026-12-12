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
#include <cwchar>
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
  suborno::engine::LayoutId layout;
};

constexpr std::array<ProfileItem, 5> kProfileItems = {{
    {&GuidProfileSuborno, L"Suborno - Borno Phonetic", suborno::engine::LayoutId::BornoPhonetic},
    {&GuidProfileAvroPhonetic, L"Suborno - Avro Phonetic", suborno::engine::LayoutId::AvroPhonetic},
    {&GuidProfileKhipro, L"Suborno - Khipro", suborno::engine::LayoutId::Khipro},
    {&GuidProfileNational, L"Suborno - National (Jatiyo)", suborno::engine::LayoutId::National},
    {&GuidProfileProbhat, L"Suborno - Probhat", suborno::engine::LayoutId::Probhat},
}};

constexpr LANGID kPreviousBengaliLanguageId =
    MAKELANGID(LANG_BANGLA, SUBLANG_BANGLA_BANGLADESH);

bool IsLayoutEnabled(const suborno::engine::SettingsState& settings,
                     suborno::engine::LayoutId layout) {
  if (settings.enabledLayouts.empty()) {
    return layout == suborno::engine::LayoutId::BornoPhonetic;
  }
  return std::ranges::find(settings.enabledLayouts, layout) != settings.enabledLayouts.end();
}

void UnregisterProfileSet(ITfInputProcessorProfileMgr* profileManager, LANGID languageId) {
  if (!profileManager) return;
  for (const ProfileItem& item : kProfileItems) {
    profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *item.guid, 0);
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

  // Use the built-in US keyboard table for physical-key translation.
  // The TSF profiles attach to the existing English (US) language; this does
  // not install a Bengali language pack or add a separate Windows language.
  const HKL usKeyboard = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (!usKeyboard) {
    profiles->Release();
    profileManager->Release();
    return FALSE;
  }

  wchar_t iconFile[MAX_PATH]{};
  const DWORD iconLength = GetModuleFileNameW(g_dllInstance, iconFile, ARRAYSIZE(iconFile));
  if (iconLength == 0 || iconLength >= ARRAYSIZE(iconFile)) {
    profiles->Release();
    profileManager->Release();
    return FALSE;
  }

  const auto settings = SettingsStore::Load();
  for (const ProfileItem& item : kProfileItems) {
    const size_t descriptionLength = std::wcslen(item.description);
    hr = profileManager->RegisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid,
        item.description, static_cast<ULONG>(descriptionLength),
        iconFile, iconLength, static_cast<ULONG>(-1),
        usKeyboard, 0, TRUE, 0);
    if (FAILED(hr)) break;

    hr = profiles->EnableLanguageProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid,
        IsLayoutEnabled(settings, item.layout) ? TRUE : FALSE);
    if (FAILED(hr)) break;
  }

  if (FAILED(hr)) {
    // Registration is transactional: do not leave a partial set of layouts.
    UnregisterProfileSet(profileManager, TEXTSERVICE_LANGID);
  } else {
    // Remove the previous releases' Bengali (Bangladesh) registrations.
    // All five Suborno layouts now belong to the existing English (US) language.
    UnregisterProfileSet(profileManager, kPreviousBengaliLanguageId);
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

  UnregisterProfileSet(profileManager, TEXTSERVICE_LANGID);
  UnregisterProfileSet(profileManager, kPreviousBengaliLanguageId);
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
