// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// CI-only integration test for TSF unregister failure propagation and retry.
// The injected test DLL is never included in the release installer.

#include "../src/tsf/Globals.h"

#include <array>
#include <cwchar>
#include <iostream>
#include <iterator>
#include <string>

namespace {

using ComRegistrationFunction = HRESULT(STDAPICALLTYPE*)();

constexpr wchar_t kClsidRegistryPath[] =
    L"CLSID\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}";
constexpr wchar_t kFailureEnvironmentVariable[] =
    L"SUBORNO_TSF_TEST_FAIL_UNREGISTER";
constexpr LANGID kEnglishUsLanguageId =
    MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
constexpr LANGID kLegacyBanglaLanguageId =
    MAKELANGID(LANG_BANGLA, SUBLANG_BANGLA_BANGLADESH);

const std::array<const GUID*, 5> kProfileGuids = {
    &suborno::tsf::GuidProfileSuborno,
    &suborno::tsf::GuidProfileAvroPhonetic,
    &suborno::tsf::GuidProfileKhipro,
    &suborno::tsf::GuidProfileNational,
    &suborno::tsf::GuidProfileProbhat,
};

bool SetFailureMode(const wchar_t* mode) {
  if (SetEnvironmentVariableW(kFailureEnvironmentVariable, mode)) return true;
  std::wcerr << L"[FAIL] Could not set failure-injection environment variable. Win32="
             << GetLastError() << L"\n";
  return false;
}

bool IsComRegistrationPresent(bool* isPresent) {
  if (!isPresent) return false;
  *isPresent = false;

  HKEY key = nullptr;
  const LONG status = RegOpenKeyExW(
      HKEY_CLASSES_ROOT, kClsidRegistryPath, 0,
      KEY_READ | KEY_WOW64_64KEY, &key);
  if (status == ERROR_SUCCESS) {
    RegCloseKey(key);
    *isPresent = true;
    return true;
  }
  if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
    return true;
  }

  std::wcerr << L"[FAIL] Could not inspect COM CLSID registration. Win32="
             << status << L"\n";
  return false;
}

const wchar_t* LanguageIdRegistryName(LANGID languageId) {
  if (languageId == kEnglishUsLanguageId) return L"0x00000409";
  if (languageId == kLegacyBanglaLanguageId) return L"0x00000845";
  return nullptr;
}

bool ReadRegisteredProfiles(LANGID languageId,
                            std::array<bool, 5>* registeredProfiles) {
  if (!registeredProfiles) return false;
  registeredProfiles->fill(false);

  const wchar_t* languageIdRegistryName = LanguageIdRegistryName(languageId);
  if (!languageIdRegistryName) {
    std::wcerr << L"[FAIL] Test requested an unsupported LANGID.\n";
    return false;
  }

  const std::wstring profileRegistryBase =
      std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}") +
      L"\\LanguageProfile\\" + languageIdRegistryName;

  for (size_t index = 0; index < kProfileGuids.size(); ++index) {
    wchar_t profileText[39]{};
    if (!suborno::tsf::CLSIDToString(
            *kProfileGuids[index], profileText, std::size(profileText))) {
      std::wcerr << L"[FAIL] Could not format a Suborno profile GUID.\n";
      return false;
    }

    const std::wstring profileKeyPath = profileRegistryBase + L"\\" + profileText;
    HKEY key = nullptr;
    const LONG status = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE, profileKeyPath.c_str(), 0,
        KEY_READ | KEY_WOW64_64KEY, &key);
    if (status == ERROR_SUCCESS) {
      (*registeredProfiles)[index] = true;
      RegCloseKey(key);
      continue;
    }
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
      continue;
    }

    std::wcerr << L"[FAIL] Could not inspect TSF profile registry state for "
               << profileText << L". Win32=" << status << L"\n";
    return false;
  }

  return true;
}

bool ProfilesMatch(LANGID languageId,
                   const std::array<bool, 5>& expected) {
  std::array<bool, 5> actual{};
  if (!ReadRegisteredProfiles(languageId, &actual)) return false;
  if (actual == expected) return true;

  std::wcerr << L"[FAIL] Unexpected registered TSF profile state for LANGID 0x"
             << std::hex << languageId << std::dec << L". Actual:";
  for (const bool value : actual) std::wcerr << L" " << (value ? L"1" : L"0");
  std::wcerr << L" expected:";
  for (const bool value : expected) std::wcerr << L" " << (value ? L"1" : L"0");
  std::wcerr << L"\n";
  return false;
}

bool ComRegistrationMatches(bool expected) {
  bool actual = false;
  if (!IsComRegistrationPresent(&actual)) return false;
  if (actual == expected) return true;

  std::wcerr << L"[FAIL] COM CLSID registration expected "
             << (expected ? L"present" : L"absent")
             << L" but was " << (actual ? L"present" : L"absent") << L".\n";
  return false;
}

bool SeedLegacyBanglaProfiles(HMODULE module) {
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr) || !profileManager) {
    std::wcerr << L"[FAIL] Could not create TSF profile manager for legacy fixture.\n";
    if (profileManager) profileManager->Release();
    return false;
  }

  const HKL usKeyboard = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  wchar_t modulePath[MAX_PATH]{};
  const DWORD modulePathLength =
      GetModuleFileNameW(module, modulePath, static_cast<DWORD>(std::size(modulePath)));
  if (!usKeyboard || modulePathLength == 0 ||
      modulePathLength >= std::size(modulePath)) {
    std::wcerr << L"[FAIL] Could not prepare the legacy TSF profile fixture. Win32="
               << GetLastError() << L"\n";
    profileManager->Release();
    return false;
  }

  constexpr std::array<const wchar_t*, 5> kLegacyDescriptions = {
      L"Legacy Suborno - Borno Phonetic",
      L"Legacy Suborno - Avro Phonetic",
      L"Legacy Suborno - Khipro",
      L"Legacy Suborno - National (Jatiyo)",
      L"Legacy Suborno - Probhat",
  };

  size_t registeredCount = 0;
  for (; registeredCount < kProfileGuids.size(); ++registeredCount) {
    const wchar_t* description = kLegacyDescriptions[registeredCount];
    hr = profileManager->RegisterProfile(
        suborno::tsf::SubornoTSFCLSID,
        kLegacyBanglaLanguageId,
        *kProfileGuids[registeredCount],
        description,
        static_cast<ULONG>(std::wcslen(description)),
        modulePath,
        modulePathLength,
        static_cast<ULONG>(-1),
        usKeyboard,
        0,
        TRUE,
        0);
    if (FAILED(hr)) break;
  }

  if (FAILED(hr)) {
    std::wcerr << L"[FAIL] Could not seed legacy 0x0845 profiles. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    for (size_t index = 0; index < registeredCount; ++index) {
      profileManager->UnregisterProfile(
          suborno::tsf::SubornoTSFCLSID, kLegacyBanglaLanguageId,
          *kProfileGuids[index], 0);
    }
    profileManager->Release();
    return false;
  }

  profileManager->Release();
  std::wcout << L"[PASS] Seeded five prior-release Suborno profiles under legacy 0x0845.\n";
  return true;
}

void PrintResult(const wchar_t* label, HRESULT hr) {
  std::wcout << label << L" HRESULT=0x" << std::hex
             << static_cast<unsigned long>(hr) << std::dec << L"\n";
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  const bool seedLegacyMode =
      argc == 3 && _wcsicmp(argv[1], L"--seed-legacy") == 0;
  if (!seedLegacyMode && argc != 2) {
    std::wcerr << L"Usage:\n"
                  L"  suborno_tsf_unregister_failure_test.exe <failure-test-dll>\n"
                  L"  suborno_tsf_unregister_failure_test.exe --seed-legacy <installed-SubornoTSF.dll>\n";
    return 2;
  }

  const HRESULT initializeResult =
      CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(initializeResult)) {
    std::wcerr << L"[FAIL] CoInitializeEx. HRESULT=0x" << std::hex
               << static_cast<unsigned long>(initializeResult) << L"\n";
    return 1;
  }

  if (seedLegacyMode) {
    HMODULE legacyDll = LoadLibraryW(argv[2]);
    if (!legacyDll) {
      std::wcerr << L"[FAIL] Could not load installed legacy TSF DLL. Win32="
                 << GetLastError() << L"\n";
      CoUninitialize();
      return 1;
    }

    bool success =
        ComRegistrationMatches(true) &&
        ProfilesMatch(kEnglishUsLanguageId,
                      std::array<bool, 5>{true, true, true, true, true}) &&
        ProfilesMatch(kLegacyBanglaLanguageId,
                      std::array<bool, 5>{false, false, false, false, false}) &&
        SeedLegacyBanglaProfiles(legacyDll) &&
        ProfilesMatch(kLegacyBanglaLanguageId,
                      std::array<bool, 5>{true, true, true, true, true});

    FreeLibrary(legacyDll);
    CoUninitialize();
    if (!success) return 1;
    std::wcout << L"[PASS] Seeded five legacy 0x0845 Suborno profiles beside the installed 0x0409 profiles.\n";
    return 0;
  }

  int exitCode = 1;
  bool registrationMayRemain = false;
  HMODULE testDll = LoadLibraryW(argv[1]);
  if (!testDll) {
    std::wcerr << L"[FAIL] Could not load failure-test DLL. Win32="
               << GetLastError() << L"\n";
    CoUninitialize();
    return 1;
  }

  const auto registerServer = reinterpret_cast<ComRegistrationFunction>(
      GetProcAddress(testDll, "DllRegisterServer"));
  const auto unregisterServer = reinterpret_cast<ComRegistrationFunction>(
      GetProcAddress(testDll, "DllUnregisterServer"));
  if (!registerServer || !unregisterServer) {
    std::wcerr << L"[FAIL] Failure-test DLL is missing COM registration exports.\n";
    FreeLibrary(testDll);
    CoUninitialize();
    return 1;
  }

  do {
    if (!ComRegistrationMatches(false) ||
        !ProfilesMatch(kEnglishUsLanguageId, std::array<bool, 5>{false, false, false, false, false}) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] CI runner already has Suborno TSF registration; refusing to overwrite it.\n";
      break;
    }

    if (!SeedLegacyBanglaProfiles(testDll) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{true, true, true, true, true})) {
      std::wcerr << L"[FAIL] Could not verify the legacy migration fixture.\n";
      break;
    }
    registrationMayRemain = true;

    HRESULT hr = registerServer();
    PrintResult(L"[INFO] Test-only TSF registration", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Could not register the failure-test TSF DLL.\n";
      break;
    }
    registrationMayRemain = true;

    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(kEnglishUsLanguageId, std::array<bool, 5>{true, true, true, true, true}) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] New registration did not retain all five 0x0409 profiles and remove all legacy 0x0845 profiles.\n";
      break;
    }
    std::wcout << L"[PASS] All five layouts registered under 0x0409; old 0x0845 profiles removed.\n";

    if (!SetFailureMode(L"profiles")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected profile-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Profile failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(kEnglishUsLanguageId, std::array<bool, 5>{true, false, false, false, false}) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] Profile failure did not preserve the failed profile and COM registration.\n";
      break;
    }
    std::wcout << L"[PASS] Profile failure propagated; partial cleanup stayed registered and retryable.\n";

    if (!SetFailureMode(L"categories")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected category-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Category failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(kEnglishUsLanguageId, std::array<bool, 5>{false, false, false, false, false}) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] Category failure did not preserve COM registration after profile cleanup.\n";
      break;
    }
    std::wcout << L"[PASS] Category failure propagated; COM registration remained for retry.\n";

    if (!SetFailureMode(nullptr)) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Final unregister retry", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Final unregister retry failed.\n";
      break;
    }
    registrationMayRemain = false;

    if (!ComRegistrationMatches(false) ||
        !ProfilesMatch(kEnglishUsLanguageId, std::array<bool, 5>{false, false, false, false, false}) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] Successful retry left COM or TSF profiles registered.\n";
      break;
    }

    std::wcout << L"[PASS] Failure-injection test verified error propagation, partial cleanup, and successful retry.\n";

    hr = unregisterServer();
    PrintResult(L"[INFO] Repeated unregister after successful cleanup", hr);
    if (FAILED(hr) ||
        !ComRegistrationMatches(false) ||
        !ProfilesMatch(kEnglishUsLanguageId, std::array<bool, 5>{false, false, false, false, false}) ||
        !ProfilesMatch(kLegacyBanglaLanguageId, std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] Repeated unregister was not idempotent.\n";
      break;
    }

    std::wcout << L"[PASS] Repeated unregister after cleanup is idempotent.\n";
    exitCode = 0;
  } while (false);

  SetFailureMode(nullptr);
  if (registrationMayRemain) {
    const HRESULT cleanupResult = unregisterServer();
    PrintResult(L"[CLEANUP] Remove temporary failure-test registration", cleanupResult);
    if (FAILED(cleanupResult)) {
      std::wcerr << L"[FAIL] Could not clean up the temporary test registration.\n";
      exitCode = 1;
    }
  }

  FreeLibrary(testDll);
  CoUninitialize();
  return exitCode;
}
