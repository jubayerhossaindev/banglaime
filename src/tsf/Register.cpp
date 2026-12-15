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

// Older Suborno releases registered these same TSF profiles under Bengali (Bangladesh).
// Keep the legacy LANGID only as a migration/unregistration target; new profiles use en-US.
constexpr LANGID kLegacyBanglaLanguageId =
    MAKELANGID(LANG_BANGLA, SUBLANG_BANGLA_BANGLADESH);

bool IsLayoutEnabled(const suborno::engine::SettingsState& settings,
                     suborno::engine::LayoutId layout) {
  if (settings.enabledLayouts.empty()) {
    return layout == suborno::engine::LayoutId::BornoPhonetic;
  }
  return std::ranges::find(settings.enabledLayouts, layout) != settings.enabledLayouts.end();
}

#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
bool ShouldInjectUnregisterFailure(const wchar_t* stage) noexcept {
  wchar_t configuredStage[32]{};
  const DWORD capacity = static_cast<DWORD>(std::size(configuredStage));
  const DWORD length = GetEnvironmentVariableW(
      L"SUBORNO_TSF_TEST_FAIL_UNREGISTER", configuredStage, capacity);
  return length > 0 && length < capacity &&
         _wcsicmp(configuredStage, stage) == 0;
}
#endif

HRESULT IsProfileRegistered(LANGID languageId,
                            REFGUID profileGuid,
                            bool* isRegistered) {
  if (!isRegistered) return E_POINTER;
  *isRegistered = false;
  if (languageId != TEXTSERVICE_LANGID &&
      languageId != kLegacyBanglaLanguageId) {
    return E_INVALIDARG;
  }

  wchar_t clsidText[CLSID_STRLEN + 1]{};
  wchar_t profileText[CLSID_STRLEN + 1]{};
  if (!CLSIDToString(SubornoTSFCLSID, clsidText, ARRAYSIZE(clsidText)) ||
      !CLSIDToString(profileGuid, profileText, ARRAYSIZE(profileText))) {
    return E_FAIL;
  }

  wchar_t languageIdText[11]{};
  const int languageIdLength = std::swprintf(
      languageIdText, std::size(languageIdText), L"0x%08X",
      static_cast<unsigned int>(languageId));
  if (languageIdLength < 0 ||
      static_cast<size_t>(languageIdLength) >= std::size(languageIdText)) {
    return E_FAIL;
  }

  const std::wstring profileKeyPath =
      std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + clsidText +
      L"\\LanguageProfile\\" + languageIdText + L"\\" + profileText;
  RegKey profileKey;
  const LONG status = profileKey.Open(
      HKEY_LOCAL_MACHINE,
      profileKeyPath.c_str(),
      KEY_READ | KEY_WOW64_64KEY);

  if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
    return S_OK;
  }
  if (status != ERROR_SUCCESS) {
    return HRESULT_FROM_WIN32(status);
  }

  *isRegistered = true;
  return S_OK;
}

HRESULT UnregisterProfileSet(ITfInputProcessorProfileMgr* profileManager, LANGID languageId,
                            bool* injectedFailureState = nullptr) {
  if (!profileManager) return E_POINTER;

  HRESULT firstFailure = S_OK;
#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  bool localInjectedProfileFailure = false;
  bool& injectedProfileFailure = injectedFailureState != nullptr
                                     ? *injectedFailureState
                                     : localInjectedProfileFailure;
#else
  (void)injectedFailureState;
#endif

  for (const ProfileItem& item : kProfileItems) {
    bool isRegistered = false;
    HRESULT hr = IsProfileRegistered(languageId, *item.guid, &isRegistered);
    if (FAILED(hr)) {
      if (SUCCEEDED(firstFailure)) firstFailure = hr;
      continue;
    }
    if (!isRegistered) continue;

#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
    if (!injectedProfileFailure && ShouldInjectUnregisterFailure(L"profiles")) {
      hr = E_ACCESSDENIED;
      injectedProfileFailure = true;
    } else {
      hr = profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *item.guid, 0);
    }
#else
    hr = profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *item.guid, 0);
#endif

    if (FAILED(hr) && SUCCEEDED(firstFailure)) {
      firstFailure = hr;
    }
  }
  return firstFailure;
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

HRESULT UnregisterServer() {
  wchar_t clsidStr[CLSID_STRLEN + 1] = {};
  if (!CLSIDToString(SubornoTSFCLSID, clsidStr, ARRAYSIZE(clsidStr))) {
    return E_FAIL;
  }

  const std::wstring keyPath = std::wstring(L"CLSID\\") + clsidStr;
  const LONG status = RegKey::RecurseDeleteKey(HKEY_CLASSES_ROOT, keyPath.c_str());
  return status == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(status);
}

HRESULT RegisterProfiles() {
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr)) return hr;
  if (!profileManager) return E_UNEXPECTED;

  ITfInputProcessorProfiles* profiles = nullptr;
  hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || !profiles) {
    profileManager->Release();
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  // Use the built-in US keyboard table for physical-key translation.
  // The TSF profiles attach to the existing English (US) language; this does
  // not install a Bengali language pack or add a separate Windows language.
  const HKL usKeyboard = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (!usKeyboard) {
    const HRESULT result = HRESULT_FROM_WIN32(GetLastError());
    profiles->Release();
    profileManager->Release();
    return FAILED(result) ? result : E_FAIL;
  }

  wchar_t iconFile[MAX_PATH]{};
  const DWORD iconLength = GetModuleFileNameW(g_dllInstance, iconFile, ARRAYSIZE(iconFile));
  if (iconLength == 0 || iconLength >= ARRAYSIZE(iconFile)) {
    profiles->Release();
    profileManager->Release();
    return E_FAIL;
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
    const HRESULT rollbackResult =
        UnregisterProfileSet(profileManager, TEXTSERVICE_LANGID);
    if (FAILED(rollbackResult)) {
      hr = rollbackResult;
    }
  } else {
    // Migrate old releases: remove the five legacy Bengali (Bangladesh) profiles.
    // This removes only Suborno TSF registrations, never a Windows language pack.
    const HRESULT legacyCleanupResult =
        UnregisterProfileSet(profileManager, kLegacyBanglaLanguageId);
    if (FAILED(legacyCleanupResult)) {
      const HRESULT rollbackResult =
          UnregisterProfileSet(profileManager, TEXTSERVICE_LANGID);
      hr = FAILED(rollbackResult) ? rollbackResult : legacyCleanupResult;
    }
  }

  profiles->Release();
  profileManager->Release();
  return hr;
}

HRESULT UnregisterProfiles() {
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr)) return hr;
  if (!profileManager) return E_UNEXPECTED;

#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  bool injectedProfileFailure = false;
  const HRESULT englishCleanupResult =
      UnregisterProfileSet(profileManager, TEXTSERVICE_LANGID,
                           &injectedProfileFailure);
  const HRESULT legacyBanglaCleanupResult =
      UnregisterProfileSet(profileManager, kLegacyBanglaLanguageId,
                           &injectedProfileFailure);
#else
  const HRESULT englishCleanupResult =
      UnregisterProfileSet(profileManager, TEXTSERVICE_LANGID);
  const HRESULT legacyBanglaCleanupResult =
      UnregisterProfileSet(profileManager, kLegacyBanglaLanguageId);
#endif
  profileManager->Release();
  return FAILED(englishCleanupResult)
             ? englishCleanupResult
             : legacyBanglaCleanupResult;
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

HRESULT RegisterCategories() {
  ITfCategoryMgr* pCatMgr = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfCategoryMgr, reinterpret_cast<void**>(&pCatMgr));
  if (FAILED(hr)) return hr;
  if (!pCatMgr) return E_UNEXPECTED;

  size_t registeredCount = 0;
  for (const GUID& guid : kSupportCategories) {
    hr = pCatMgr->RegisterCategory(SubornoTSFCLSID, guid, SubornoTSFCLSID);
    if (FAILED(hr)) {
      HRESULT rollbackResult = S_OK;
      for (size_t i = 0; i < registeredCount; ++i) {
        const HRESULT removeResult =
            pCatMgr->UnregisterCategory(SubornoTSFCLSID, kSupportCategories[i], SubornoTSFCLSID);
        if (FAILED(removeResult) && SUCCEEDED(rollbackResult)) {
          rollbackResult = removeResult;
        }
      }
      pCatMgr->Release();
      return FAILED(rollbackResult) ? rollbackResult : hr;
    }
    ++registeredCount;
  }

  pCatMgr->Release();
  return S_OK;
}

HRESULT UnregisterCategories() {
#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  if (ShouldInjectUnregisterFailure(L"categories")) return E_ACCESSDENIED;
#endif
  ITfCategoryMgr* pCatMgr = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfCategoryMgr, reinterpret_cast<void**>(&pCatMgr));
  if (FAILED(hr)) return hr;
  if (!pCatMgr) return E_UNEXPECTED;

  IEnumGUID* categoryEnumerator = nullptr;
  hr = pCatMgr->EnumCategoriesInItem(SubornoTSFCLSID, &categoryEnumerator);
  if (FAILED(hr) || !categoryEnumerator) {
    pCatMgr->Release();
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  std::array<bool, kSupportCategories.size()> registeredCategories{};
  while (true) {
    GUID registeredCategory{};
    ULONG fetched = 0;
    hr = categoryEnumerator->Next(1, &registeredCategory, &fetched);
    if (hr == S_FALSE) {
      hr = S_OK;
      break;
    }
    if (FAILED(hr)) break;
    if (fetched != 1) {
      hr = E_UNEXPECTED;
      break;
    }

    for (size_t index = 0; index < kSupportCategories.size(); ++index) {
      if (IsEqualGUID(registeredCategory, kSupportCategories[index])) {
        registeredCategories[index] = true;
        break;
      }
    }
  }
  categoryEnumerator->Release();

  if (FAILED(hr)) {
    pCatMgr->Release();
    return hr;
  }

  HRESULT firstFailure = S_OK;
  for (size_t index = 0; index < kSupportCategories.size(); ++index) {
    if (!registeredCategories[index]) continue;
    const HRESULT removeResult = pCatMgr->UnregisterCategory(
        SubornoTSFCLSID, kSupportCategories[index], SubornoTSFCLSID);
    if (FAILED(removeResult) && SUCCEEDED(firstFailure)) {
      firstFailure = removeResult;
    }
  }

  pCatMgr->Release();
  return firstFailure;
}

}  // namespace suborno::tsf
