// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Registration of the Suborno text service with COM and TSF.
//
// The single Suborno profile is attached to the built-in English (United
// Bangladesh) language identity (LANGID 0x0845) and to the US keyboard layout
// table ("00000409") used for physical-key translation. All five internal
// layouts run on that one profile; the layout is selected from the per-user
// registry settings, not by switching TSF profiles. Nothing here installs a
// Bengali Windows language pack or adds a Windows language. Legacy
// per-layout profiles from older installs are unregistered here so no stale
// profile survives an upgrade or an uninstall.

#include "Define.h"
#include "Globals.h"
#include "Private.h"
#include "RegKey.h"

#include <algorithm>
#include <array>
#include <cwchar>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace suborno::tsf {

namespace {

static_assert(TEXTSERVICE_LANGID == 0x0845,
              "Suborno profile LANGID is Bangla (Bangladesh) 0x0845.");

// Owns one COM interface reference and releases it exactly once.
struct ComReleaser {
  template <typename Interface> void operator()(Interface *instance) const noexcept {
    if (instance != nullptr) {
      instance->Release();
    }
  }
};

template <typename Interface> using ComPtr = std::unique_ptr<Interface, ComReleaser>;

// Creates an in-process COM object. A failed creation propagates its
// HRESULT; a successful creation that yields no object is E_UNEXPECTED.
template <typename Interface>
HRESULT CreateComObject(REFCLSID classId, REFIID interfaceId, ComPtr<Interface> &object) {
  Interface *raw = nullptr;
  const HRESULT hr = CoCreateInstance(classId, nullptr, CLSCTX_INPROC_SERVER, interfaceId,
                                      reinterpret_cast<void **>(&raw));
  object.reset(raw);
  if (FAILED(hr)) {
    return hr;
  }
  return object ? S_OK : E_UNEXPECTED;
}

// Remembers the first failing HRESULT of a multi-step operation while the
// remaining steps still run to completion.
struct FirstFailure {
  HRESULT value = S_OK;

  void Record(HRESULT hr) noexcept {
    if (FAILED(hr) && SUCCEEDED(value)) {
      value = hr;
    }
  }
};

// The TSF categories this text service declares support for. The SDK
// exports these GUIDs as extern objects, so the table cannot be constexpr.
//
const std::array<GUID, 6> kDeclaredCategories = {
    GUID_TFCAT_TIP_KEYBOARD,
    GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
    GUID_TFCAT_TIPCAP_SECUREMODE,
    GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
};

// Single-profile design: only GuidProfileSuborno is registered, described
// as "Suborno IME" under Bangla (Bangladesh) 0x0845.
constexpr std::wstring_view kProfileDescription = L"Suborno IME";

// Legacy per-layout profiles from older installs. Registration unregisters
// these (upgrade cleanup) and unregistration removes all five GUIDs.
constexpr std::array<const GUID *, 4> kLegacyProfileGuids = {
    &GuidProfileAvroPhonetic,
    &GuidProfileKhipro,
    &GuidProfileNational,
    &GuidProfileProbhat,
};

constexpr std::array<const GUID *, 5> kAllProfileGuids = {
    &GuidProfileSuborno,  &GuidProfileAvroPhonetic, &GuidProfileKhipro,
    &GuidProfileNational, &GuidProfileProbhat,
};

// "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}" text for a GUID, or nothing
// when the conversion fails.
std::optional<std::wstring> GuidText(REFGUID guid) {
  wchar_t text[CLSID_STRLEN + 1]{};
  if (!CLSIDToString(guid, text, ARRAYSIZE(text))) {
    return std::nullopt;
  }
  return std::wstring(text);
}

// Full path of this DLL, or nothing when it cannot be determined or does
// not fit the MAX_PATH buffer callers historically rely on.
std::optional<std::wstring> ModulePath() {
  wchar_t path[MAX_PATH]{};
  const DWORD length = GetModuleFileNameW(g_dllInstance, path, ARRAYSIZE(path));
  if (length == 0 || length >= ARRAYSIZE(path)) {
    return std::nullopt;
  }
  return std::wstring(path, length);
}

#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
// Test builds can force one unregister stage to fail by naming it in the
// SUBORNO_TSF_TEST_FAIL_UNREGISTER environment variable.
bool FailureInjectedFor(const wchar_t *stage) noexcept {
  wchar_t configured[32]{};
  const DWORD capacity = static_cast<DWORD>(std::size(configured));
  const DWORD length =
      GetEnvironmentVariableW(L"SUBORNO_TSF_TEST_FAIL_UNREGISTER", configured, capacity);
  return length > 0 && length < capacity && _wcsicmp(configured, stage) == 0;
}
#endif

// Reports whether TSF currently has this profile registered, by looking
// for the profile's key under the CTF TIP registry tree (64-bit view).
HRESULT ProfileIsRegistered(LANGID languageId, REFGUID profileGuid, bool *isRegistered) {
  if (isRegistered == nullptr) {
    return E_POINTER;
  }
  *isRegistered = false;
  // Upgrade cleanup: also accept the previous 0x0409 registration so
  // upgrade/uninstall cleanup can remove the stale profile.
  if (languageId != TEXTSERVICE_LANGID && languageId != 0x0409) {
    return E_INVALIDARG;
  }

  const std::optional<std::wstring> clsidText = GuidText(SubornoTSFCLSID);
  const std::optional<std::wstring> profileText = GuidText(profileGuid);
  if (!clsidText || !profileText) {
    return E_FAIL;
  }

  wchar_t languageIdText[11]{};
  const int languageIdLength = std::swprintf(languageIdText, std::size(languageIdText), L"0x%08X",
                                             static_cast<unsigned int>(languageId));
  if (languageIdLength < 0 ||
      static_cast<std::size_t>(languageIdLength) >= std::size(languageIdText)) {
    return E_FAIL;
  }

  std::wstring keyPath = L"SOFTWARE\\Microsoft\\CTF\\TIP\\";
  keyPath += *clsidText;
  keyPath += L"\\LanguageProfile\\";
  keyPath += languageIdText;
  keyPath += L'\\';
  keyPath += *profileText;

  RegKey profileKey;
  const LONG status =
      profileKey.Open(HKEY_LOCAL_MACHINE, keyPath.c_str(), KEY_READ | KEY_WOW64_64KEY);
  if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
    return S_OK;
  }
  if (status != ERROR_SUCCESS) {
    return HRESULT_FROM_WIN32(status);
  }
  *isRegistered = true;
  return S_OK;
}

// Removes every profile of the given set that is currently registered.
// Profiles that are absent are skipped, every removal is attempted, and the
// first failure (if any) is returned.
HRESULT RemoveProfiles(ITfInputProcessorProfileMgr *profileManager, LANGID languageId,
                       std::span<const GUID *const> profileGuids) {
  if (profileManager == nullptr) {
    return E_POINTER;
  }

  FirstFailure failure;
#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  bool failureInjected = false;
#endif
  for (const GUID *profileGuid : profileGuids) {
    bool isRegistered = false;
    HRESULT hr = ProfileIsRegistered(languageId, *profileGuid, &isRegistered);
    if (FAILED(hr)) {
      failure.Record(hr);
      continue;
    }
    if (!isRegistered) {
      continue;
    }

#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
    if (!failureInjected && FailureInjectedFor(L"profiles")) {
      hr = E_ACCESSDENIED;
      failureInjected = true;
    } else {
      hr = profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *profileGuid, 0);
    }
#else
    hr = profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *profileGuid, 0);
#endif
    failure.Record(hr);
  }
  return failure.value;
}

} // namespace

BOOL RegisterServer() {
  const std::optional<std::wstring> clsidText = GuidText(SubornoTSFCLSID);
  if (!clsidText) {
    return FALSE;
  }

  RegKey clsidKey;
  const std::wstring clsidKeyPath = L"CLSID\\" + *clsidText;
  if (clsidKey.Create(HKEY_CLASSES_ROOT, clsidKeyPath.c_str(), KEY_WRITE) != ERROR_SUCCESS) {
    return FALSE;
  }
  if (clsidKey.SetString(nullptr, TEXTSERVICE_DESC) != ERROR_SUCCESS) {
    return FALSE;
  }

  RegKey inprocKey;
  if (inprocKey.Create(clsidKey.Get(), L"InProcServer32", KEY_WRITE) != ERROR_SUCCESS) {
    return FALSE;
  }

  const std::optional<std::wstring> modulePath = ModulePath();
  if (!modulePath) {
    return FALSE;
  }
  if (inprocKey.SetString(nullptr, *modulePath) != ERROR_SUCCESS) {
    return FALSE;
  }
  if (inprocKey.SetString(L"ThreadingModel", TEXTSERVICE_MODEL) != ERROR_SUCCESS) {
    return FALSE;
  }
  return TRUE;
}

HRESULT UnregisterServer() {
  const std::optional<std::wstring> clsidText = GuidText(SubornoTSFCLSID);
  if (!clsidText) {
    return E_FAIL;
  }

  const std::wstring clsidKeyPath = L"CLSID\\" + *clsidText;
  const LONG status = RegKey::RecurseDeleteKey(HKEY_CLASSES_ROOT, clsidKeyPath.c_str());
  return status == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(status);
}

HRESULT RegisterProfiles() {
  ComPtr<ITfInputProcessorProfileMgr> profileManager;
  HRESULT hr = CreateComObject(CLSID_TF_InputProcessorProfiles, IID_ITfInputProcessorProfileMgr,
                               profileManager);
  if (FAILED(hr)) {
    return hr;
  }

  ComPtr<ITfInputProcessorProfiles> profiles;
  hr = CreateComObject(CLSID_TF_InputProcessorProfiles, IID_ITfInputProcessorProfiles, profiles);
  if (FAILED(hr)) {
    return hr;
  }

  // Substitute layout handle for RegisterProfile only. This runs in the
  // registration/installer process, never in a typing thread or key
  // path (loading a layout there deactivated the Bangla profile;
  // key translation uses the own UsQwertyKey table instead).
  const HKL usKeyboard = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (usKeyboard == nullptr) {
    const HRESULT result = HRESULT_FROM_WIN32(GetLastError());
    return FAILED(result) ? result : E_FAIL;
  }

  const std::optional<std::wstring> iconFile = ModulePath();
  if (!iconFile) {
    return E_FAIL;
  }

  // Upgrade cleanup first: a leftover legacy profile would keep showing up
  // as a separate keyboard in Windows settings next to the single profile.
  hr = RemoveProfiles(profileManager.get(), TEXTSERVICE_LANGID, kLegacyProfileGuids);
  if (SUCCEEDED(hr)) {
    // Upgrade safety: remove any stale profile
    // registered under the previous 0x0409 langid.
    hr = RemoveProfiles(profileManager.get(), 0x0409, kAllProfileGuids);
  }
  bool registrationAttempted = false;
  if (SUCCEEDED(hr)) {
    registrationAttempted = true;
    hr = profileManager->RegisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, GuidProfileSuborno, kProfileDescription.data(),
        static_cast<ULONG>(kProfileDescription.size()), iconFile->c_str(),
        static_cast<ULONG>(iconFile->size()), static_cast<ULONG>(-1), usKeyboard, 0, FALSE, 0);
  }
  if (SUCCEEDED(hr)) {
    // Always enabled: Bangla/English is an internal mode (registry
    // ImeEnabled + keyboard open/close compartment), not profile enablement.
    hr = profiles->EnableLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, GuidProfileSuborno,
                                         TRUE);
  }

  if (FAILED(hr) && registrationAttempted) {
    // Registration is transactional: do not leave a partial profile set.
    // (A legacy-cleanup failure happens before anything new is registered,
    // so it must not delete a pre-existing single profile.)
    const HRESULT rollback =
        RemoveProfiles(profileManager.get(), TEXTSERVICE_LANGID, kAllProfileGuids);
    if (FAILED(rollback)) {
      hr = rollback;
    }
  }
  return hr;
}

HRESULT UnregisterProfiles() {
  ComPtr<ITfInputProcessorProfileMgr> profileManager;
  const HRESULT hr = CreateComObject(CLSID_TF_InputProcessorProfiles,
                                     IID_ITfInputProcessorProfileMgr, profileManager);
  if (FAILED(hr)) {
    return hr;
  }
  const HRESULT current =
      RemoveProfiles(profileManager.get(), TEXTSERVICE_LANGID, kAllProfileGuids);
  // Also remove any stale 0x0409 registration from older builds.
  const HRESULT stale = RemoveProfiles(profileManager.get(), 0x0409, kAllProfileGuids);
  return FAILED(current) ? current : stale;
}

BOOL UpdateProfileRegistration(REFGUID guidProfile, BOOL enable) {
  ComPtr<ITfInputProcessorProfiles> profiles;
  const HRESULT hr =
      CreateComObject(CLSID_TF_InputProcessorProfiles, IID_ITfInputProcessorProfiles, profiles);
  if (FAILED(hr)) {
    return FALSE;
  }
  const HRESULT enableResult =
      profiles->EnableLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, guidProfile, enable);
  return SUCCEEDED(enableResult) ? TRUE : FALSE;
}

HRESULT RegisterCategories() {
  ComPtr<ITfCategoryMgr> categoryManager;
  HRESULT hr = CreateComObject(CLSID_TF_CategoryMgr, IID_ITfCategoryMgr, categoryManager);
  if (FAILED(hr)) {
    return hr;
  }

  // Upgrade cleanup: earlier builds declared COMLESS without a matching
  // implementation. Category registration persists in the registry across
  // upgrades, so explicitly drop it; failure only means the category was
  // never registered on this machine.
  categoryManager->UnregisterCategory(SubornoTSFCLSID, GUID_TFCAT_TIPCAP_COMLESS, SubornoTSFCLSID);
  // The 2026-12-23 UIELEMENTENABLED category-only diagnostic build declared
  // this category; it changed nothing on the user PC, so drop any stale
  // registration left by that build.
  categoryManager->UnregisterCategory(SubornoTSFCLSID, GUID_TFCAT_TIPCAP_UIELEMENTENABLED,
                                      SubornoTSFCLSID);

  std::size_t registeredCount = 0;
  for (const GUID &category : kDeclaredCategories) {
    hr = categoryManager->RegisterCategory(SubornoTSFCLSID, category, SubornoTSFCLSID);
    if (FAILED(hr)) {
      // Undo the categories registered so far, in registration order.
      FirstFailure rollback;
      for (const GUID &registered :
           std::span<const GUID>(kDeclaredCategories).first(registeredCount)) {
        rollback.Record(
            categoryManager->UnregisterCategory(SubornoTSFCLSID, registered, SubornoTSFCLSID));
      }
      return FAILED(rollback.value) ? rollback.value : hr;
    }
    ++registeredCount;
  }
  return S_OK;
}

HRESULT UnregisterCategories() {
#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  if (FailureInjectedFor(L"categories")) {
    return E_ACCESSDENIED;
  }
#endif

  ComPtr<ITfCategoryMgr> categoryManager;
  HRESULT hr = CreateComObject(CLSID_TF_CategoryMgr, IID_ITfCategoryMgr, categoryManager);
  if (FAILED(hr)) {
    return hr;
  }

  ComPtr<IEnumGUID> categoryEnumerator;
  {
    IEnumGUID *rawEnumerator = nullptr;
    hr = categoryManager->EnumCategoriesInItem(SubornoTSFCLSID, &rawEnumerator);
    categoryEnumerator.reset(rawEnumerator);
    if (FAILED(hr)) {
      return hr;
    }
    if (!categoryEnumerator) {
      return E_UNEXPECTED;
    }
  }

  // Find which of the declared categories are actually registered; any
  // other category found on the item is left alone.
  std::array<bool, kDeclaredCategories.size()> present{};
  while (true) {
    GUID enumerated{};
    ULONG fetched = 0;
    hr = categoryEnumerator->Next(1, &enumerated, &fetched);
    if (hr == S_FALSE) {
      hr = S_OK;
      break;
    }
    if (FAILED(hr)) {
      break;
    }
    if (fetched != 1) {
      hr = E_UNEXPECTED;
      break;
    }
    const auto match =
        std::ranges::find_if(kDeclaredCategories, [&enumerated](const GUID &category) {
          return IsEqualGUID(enumerated, category) != FALSE;
        });
    if (match != kDeclaredCategories.end()) {
      present[static_cast<std::size_t>(std::distance(kDeclaredCategories.begin(), match))] = true;
    }
  }
  categoryEnumerator.reset();

  if (FAILED(hr)) {
    return hr;
  }

  FirstFailure failure;
  for (std::size_t index = 0; index < kDeclaredCategories.size(); ++index) {
    if (!present[index]) {
      continue;
    }
    failure.Record(categoryManager->UnregisterCategory(SubornoTSFCLSID, kDeclaredCategories[index],
                                                       SubornoTSFCLSID));
  }
  return failure.value;
}

} // namespace suborno::tsf
