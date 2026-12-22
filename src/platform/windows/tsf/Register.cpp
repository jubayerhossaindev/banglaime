// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Registration of the Suborno text service with COM and TSF.
//
// Every profile is attached to the built-in English (United States)
// language identity (LANGID 0x0409) and to the US keyboard layout table
// ("00000409") used for physical-key translation. Nothing here installs a
// Bengali Windows language pack, adds a Windows language, or touches the
// language-bar indicator setting; the profiles simply live under the
// existing en-US identity.

#include "Define.h"
#include "Globals.h"
#include "Private.h"
#include "RegKey.h"
#include "SettingsStore.h"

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

static_assert(TEXTSERVICE_LANGID == 0x0409,
              "Suborno profiles register under English (United States) only.");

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
const std::array<GUID, 7> kDeclaredCategories = {
    GUID_TFCAT_TIP_KEYBOARD,
    GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
    GUID_TFCAT_TIPCAP_SECUREMODE,
    GUID_TFCAT_TIPCAP_COMLESS,
    GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
};

struct ProfileRegistration {
  const GUID *profileGuid;
  std::wstring_view description;
  suborno::engine::LayoutId layout;
};

// One TSF profile per layout, registered in this order.
constexpr std::array<ProfileRegistration, 5> kProfiles = {{
    {&GuidProfileSuborno, L"Suborno - Borno Phonetic", suborno::engine::LayoutId::BornoPhonetic},
    {&GuidProfileAvroPhonetic, L"Suborno - Avro Phonetic", suborno::engine::LayoutId::AvroPhonetic},
    {&GuidProfileKhipro, L"Suborno - Khipro", suborno::engine::LayoutId::Khipro},
    {&GuidProfileNational, L"Suborno - National (Jatiyo)", suborno::engine::LayoutId::National},
    {&GuidProfileProbhat, L"Suborno - Probhat", suborno::engine::LayoutId::Probhat},
}};

// A layout starts enabled when the settings list names it. An empty list
// means only the default Borno Phonetic layout is enabled.
bool LayoutStartsEnabled(const suborno::engine::SettingsState &settings,
                         suborno::engine::LayoutId layout) {
  if (settings.enabledLayouts.empty()) {
    return layout == suborno::engine::LayoutId::BornoPhonetic;
  }
  return std::ranges::contains(settings.enabledLayouts, layout);
}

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
  if (languageId != TEXTSERVICE_LANGID) {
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

// Removes every profile of the set that is currently registered. Profiles
// that are absent are skipped, every removal is attempted, and the first
// failure (if any) is returned.
HRESULT RemoveAllProfiles(ITfInputProcessorProfileMgr *profileManager, LANGID languageId) {
  if (profileManager == nullptr) {
    return E_POINTER;
  }

  FirstFailure failure;
#ifdef SUBORNO_TSF_ENABLE_FAILURE_INJECTION
  bool failureInjected = false;
#endif
  for (const ProfileRegistration &profile : kProfiles) {
    bool isRegistered = false;
    HRESULT hr = ProfileIsRegistered(languageId, *profile.profileGuid, &isRegistered);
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
      hr = profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *profile.profileGuid, 0);
    }
#else
    hr = profileManager->UnregisterProfile(SubornoTSFCLSID, languageId, *profile.profileGuid, 0);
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

  // Physical keys are translated through the built-in US keyboard table.
  const HKL usKeyboard = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (usKeyboard == nullptr) {
    const HRESULT result = HRESULT_FROM_WIN32(GetLastError());
    return FAILED(result) ? result : E_FAIL;
  }

  const std::optional<std::wstring> iconFile = ModulePath();
  if (!iconFile) {
    return E_FAIL;
  }

  const suborno::engine::SettingsState settings = SettingsStore::Load();
  for (const ProfileRegistration &profile : kProfiles) {
    hr = profileManager->RegisterProfile(
        SubornoTSFCLSID, TEXTSERVICE_LANGID, *profile.profileGuid, profile.description.data(),
        static_cast<ULONG>(profile.description.size()), iconFile->c_str(),
        static_cast<ULONG>(iconFile->size()), static_cast<ULONG>(-1), usKeyboard, 0, TRUE, 0);
    if (FAILED(hr)) {
      break;
    }

    hr = profiles->EnableLanguageProfile(SubornoTSFCLSID, TEXTSERVICE_LANGID, *profile.profileGuid,
                                         LayoutStartsEnabled(settings, profile.layout) ? TRUE
                                                                                       : FALSE);
    if (FAILED(hr)) {
      break;
    }
  }

  if (FAILED(hr)) {
    // A partial set of layouts must not survive a failed registration.
    const HRESULT rollback = RemoveAllProfiles(profileManager.get(), TEXTSERVICE_LANGID);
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
  return RemoveAllProfiles(profileManager.get(), TEXTSERVICE_LANGID);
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
