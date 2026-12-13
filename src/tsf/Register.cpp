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
const std::array<GUID, 6> kSupportCategories = {
    GUID_TFCAT_TIP_KEYBOARD,
    GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
    GUID_TFCAT_TIPCAP_SECUREMODE,
    GUID_TFCAT_TIPCAP_COMLESS,
    GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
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

HRESULT UnregisterProfileSet(
    ITfInputProcessorProfileMgr* profileManager,
    ITfInputProcessorProfiles* profiles,
    LANGID languageId) {
  if (!profileManager || !profiles) return E_POINTER;
  if (languageId != TEXTSERVICE_LANGID &&
      languageId != ENGLISH_COMPAT_TEXTSERVICE_LANGID) return E_INVALIDARG;

#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  if (ShouldInjectUnregisterFailure(L"profiles")) {
    return E_ACCESSDENIED;
  }
#endif

  // User-enabled state is stored separately from the machine CTF/TIP owner
  // tree. If that tree was removed manually, UnregisterProfile alone can
  // return S_OK while Windows still reports the per-user profiles enabled.
  // Explicitly disable every Suborno layout first, using TSF's user-profile
  // API rather than editing undocumented/current-user registry values.
  for (const ProfileItem& item : kProfileItems) {
    BOOL isEnabled = FALSE;
    HRESULT hr = profiles->IsEnabledLanguageProfile(
        SubornoTSFCLSID, languageId, *item.guid, &isEnabled);
    if (FAILED(hr)) {
      return hr;
    }
    if (!isEnabled) continue;

    hr = profiles->EnableLanguageProfile(
        SubornoTSFCLSID, languageId, *item.guid, FALSE);
    if (FAILED(hr)) {
      return hr;
    }
  }

  // Do not use the HKLM\\SOFTWARE\\Microsoft\\CTF\\TIP tree as the
  // source of truth. Ask the TSF profile manager to remove the complete
  // machine registration set even when its registry owner tree is absent.
  return profileManager->UnregisterProfile(
      SubornoTSFCLSID, languageId, GUID_NULL, TF_URP_ALLPROFILES);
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

  // TSF registration APIs remove each profile and category, but Windows can
  // retain the now-empty CTF TIP owner key. Remove that Suborno-owned registry
  // tree explicitly after every TSF API unregistration succeeded; otherwise
  // installers see a stale TIP registration and cannot complete an upgrade.
  const std::wstring tipKeyPath =
      std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + clsidStr;
  const LONG tipStatus =
      RegKey::RecurseDeleteKey(HKEY_LOCAL_MACHINE, tipKeyPath.c_str());
  if (tipStatus != ERROR_SUCCESS) {
    return HRESULT_FROM_WIN32(tipStatus);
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

  // Match BornoTSF's profile mapping: Bengali (Bangladesh) is the
  // text-service language, and the built-in US keyboard is its substitute.
  // Loading the existing layout does not install a Windows language pack.
  HKL substituteLayout =
      LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (!substituteLayout) {
    const DWORD error = GetLastError();
    profiles->Release();
    profileManager->Release();
    return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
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
    const BOOL enabled = IsLayoutEnabled(settings, item.layout) ? TRUE : FALSE;

    // BornoTSF-compatible primary profile: Bengali (Bangladesh) identity
    // with the built-in English (US) keyboard as its substitute.
    hr = profileManager->RegisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid,
        item.description, static_cast<ULONG>(descriptionLength),
        iconFile, iconLength, static_cast<ULONG>(-1),
        substituteLayout, 0, TRUE, 0);
    if (FAILED(hr)) break;

    hr = profiles->EnableLanguageProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *item.guid, enabled);
    if (FAILED(hr)) break;

    // Windows keeps en-US as the current input language on machines that do
    // not add Bengali to the user language list. Register a hidden alias with
    // the same profile GUID so Top Bar activation is immediate in that
    // session. This does not add a Windows language or a custom language bar.
    hr = profileManager->RegisterProfile(
        SubornoTSFCLSID, ENGLISH_COMPAT_TEXTSERVICE_LANGID, *item.guid,
        item.description, static_cast<ULONG>(descriptionLength),
        iconFile, iconLength, static_cast<ULONG>(-1),
        substituteLayout, 0, TRUE, TF_RP_HIDDENINSETTINGUI);
    if (FAILED(hr)) break;

    hr = profiles->EnableLanguageProfile(
        SubornoTSFCLSID, ENGLISH_COMPAT_TEXTSERVICE_LANGID, *item.guid, enabled);
    if (FAILED(hr)) break;
  }

  if (FAILED(hr)) {
    // Registration is transactional: do not leave a partial set of layouts.
    HRESULT rollbackResult =
        UnregisterProfileSet(profileManager, profiles, TEXTSERVICE_LANGID);
    if (SUCCEEDED(rollbackResult)) {
      rollbackResult = UnregisterProfileSet(
          profileManager, profiles, ENGLISH_COMPAT_TEXTSERVICE_LANGID);
    }
    if (FAILED(rollbackResult)) {
      hr = rollbackResult;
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

  ITfInputProcessorProfiles* profiles = nullptr;
  hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || !profiles) {
    profileManager->Release();
    return FAILED(hr) ? hr : E_UNEXPECTED;
  }

  HRESULT profileCleanupResult =
      UnregisterProfileSet(profileManager, profiles, TEXTSERVICE_LANGID);
  if (SUCCEEDED(profileCleanupResult) &&
      ENGLISH_COMPAT_TEXTSERVICE_LANGID != TEXTSERVICE_LANGID) {
    // Remove the hidden en-US aliases together with the primary Bengali
    // profiles. Uninstall remains idempotent across both TSF identities.
    profileCleanupResult = UnregisterProfileSet(
        profileManager, profiles, ENGLISH_COMPAT_TEXTSERVICE_LANGID);
  }
  profiles->Release();
  profileManager->Release();
  return profileCleanupResult;
}

BOOL UpdateProfileRegistration(REFGUID guidProfile, BOOL enable) {
  ITfInputProcessorProfiles* pProfiles = nullptr;
  const HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                      CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfiles,
                                      reinterpret_cast<void**>(&pProfiles));
  if (FAILED(hr) || !pProfiles) {
    return FALSE;
  }
  const HRESULT primaryResult = pProfiles->EnableLanguageProfile(
      SubornoTSFCLSID, TEXTSERVICE_LANGID, guidProfile, enable);
  const HRESULT compatibilityResult = pProfiles->EnableLanguageProfile(
      SubornoTSFCLSID, ENGLISH_COMPAT_TEXTSERVICE_LANGID, guidProfile, enable);
  pProfiles->Release();
  return SUCCEEDED(primaryResult) && SUCCEEDED(compatibilityResult) ? TRUE : FALSE;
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

  wchar_t clsidText[CLSID_STRLEN + 1]{};
  if (!CLSIDToString(SubornoTSFCLSID, clsidText, ARRAYSIZE(clsidText))) {
    return E_FAIL;
  }
  const std::wstring tipKeyPath =
      std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + clsidText;
  RegKey tipKey;
  const LONG tipKeyStatus = tipKey.Open(
      HKEY_LOCAL_MACHINE, tipKeyPath.c_str(), KEY_READ | KEY_WOW64_64KEY);
  if (tipKeyStatus == ERROR_FILE_NOT_FOUND ||
      tipKeyStatus == ERROR_PATH_NOT_FOUND) {
    // Category registrations are machine-owned entries beneath this TIP
    // owner tree. If the entire tree was already removed (for example by a
    // previous interrupted/manual repair), there are no category entries
    // left for the category manager to remove. Profile removal above is
    // deliberately unconditional and is what clears TSF/user profile state.
    return S_OK;
  }
  if (tipKeyStatus != ERROR_SUCCESS) {
    return HRESULT_FROM_WIN32(tipKeyStatus);
  }
  tipKey.Close();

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
