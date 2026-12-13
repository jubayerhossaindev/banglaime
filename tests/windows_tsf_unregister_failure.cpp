// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// CI-only integration test for TSF unregister failure propagation and retry.
// The injected test DLL is never included in the release installer.

#include "../src/tsf/Globals.h"

#include <array>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>

namespace {

using ComRegistrationFunction = HRESULT(STDAPICALLTYPE*)();

constexpr wchar_t kClsidRegistryPath[] =
    L"CLSID\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}";
constexpr wchar_t kFailureEnvironmentVariable[] =
    L"SUBORNO_TSF_TEST_FAIL_UNREGISTER";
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

bool ReadRegisteredProfiles(std::array<bool, 5>* registeredProfiles, LANGID languageId) {
  if (!registeredProfiles ||
      (languageId != TEXTSERVICE_LANGID &&
       languageId != ENGLISH_COMPAT_TEXTSERVICE_LANGID)) return false;
  registeredProfiles->fill(false);

  const wchar_t* languageKey =
      languageId == TEXTSERVICE_LANGID ? L"0x00000845" : L"0x00000409";
  const std::wstring profileRegistryBase =
      std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}\\LanguageProfile\\") +
      languageKey;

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

bool ProfilesMatch(const std::array<bool, 5>& expected, LANGID languageId) {
  std::array<bool, 5> actual{};
  if (!ReadRegisteredProfiles(&actual, languageId)) return false;
  if (actual == expected) return true;

  std::wcerr << L"[FAIL] Unexpected registered TSF profile state for LANGID 0x"
             << std::hex << languageId << L". Actual:";
  for (const bool value : actual) std::wcerr << L" " << (value ? L"1" : L"0");
  std::wcerr << L" expected:";
  for (const bool value : expected) std::wcerr << L" " << (value ? L"1" : L"0");
  std::wcerr << L"\n";
  return false;
}

void PrintProfileRegistrationDiagnostics() {
  ITfInputProcessorProfileMgr* manager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&manager));
  if (FAILED(hr) || !manager) {
    std::wcerr << L"[DIAG] Could not create profile manager; HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << L"\n";
  } else {
    for (const LANGID languageId :
         std::array<LANGID, 2>{TEXTSERVICE_LANGID, ENGLISH_COMPAT_TEXTSERVICE_LANGID}) {
      for (const GUID* guid : kProfileGuids) {
        TF_INPUTPROCESSORPROFILE profile{};
        hr = manager->GetProfile(
            TF_PROFILETYPE_INPUTPROCESSOR, languageId,
            suborno::tsf::SubornoTSFCLSID, *guid, nullptr, &profile);
        std::wcout << L"[DIAG] GetProfile LANGID=0x" << std::hex
                   << languageId << L" HRESULT=0x"
                   << static_cast<unsigned long>(hr);
        if (hr == S_OK) {
          std::wcout << L" returned LANGID=0x" << profile.langid
                     << L" substitute HKL=0x"
                     << reinterpret_cast<ULONG_PTR>(profile.hklSubstitute);
        }
        std::wcout << L"\n";
      }
    }
    manager->Release();
  }

  const std::wstring machinePath =
      L"SOFTWARE\\Microsoft\\CTF\\TIP\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}\\LanguageProfile";
  const std::wstring userPath =
      L"Software\\Microsoft\\CTF\\TIP\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}\\LanguageProfile";
  const std::array<std::pair<HKEY, const wchar_t*>, 2> roots = {{
      {HKEY_LOCAL_MACHINE, L"HKLM"},
      {HKEY_CURRENT_USER, L"HKCU"},
  }};
  const std::array<const std::wstring*, 2> paths = {{
      &machinePath, &userPath,
  }};
  for (size_t rootIndex = 0; rootIndex < roots.size(); ++rootIndex) {
    HKEY languageRoot = nullptr;
    const LONG openStatus = RegOpenKeyExW(
        roots[rootIndex].first, paths[rootIndex]->c_str(), 0,
        KEY_READ | KEY_WOW64_64KEY, &languageRoot);
    std::wcout << L"[DIAG] " << roots[rootIndex].second
               << L" LanguageProfile root status=" << openStatus << L"\n";
    if (openStatus != ERROR_SUCCESS) continue;

    DWORD languageIndex = 0;
    while (true) {
      wchar_t languageName[128]{};
      DWORD languageNameLength = ARRAYSIZE(languageName);
      FILETIME lastWrite{};
      const LONG enumStatus = RegEnumKeyExW(
          languageRoot, languageIndex++, languageName, &languageNameLength,
          nullptr, nullptr, nullptr, &lastWrite);
      if (enumStatus == ERROR_NO_MORE_ITEMS) break;
      if (enumStatus != ERROR_SUCCESS) {
        std::wcout << L"[DIAG] " << roots[rootIndex].second
                   << L" language enumeration status=" << enumStatus << L"\n";
        break;
      }
      HKEY languageKey = nullptr;
      if (RegOpenKeyExW(languageRoot, languageName, 0, KEY_READ,
                        &languageKey) != ERROR_SUCCESS) {
        continue;
      }
      DWORD profileIndex = 0;
      DWORD profileCount = 0;
      while (true) {
        wchar_t profileName[128]{};
        DWORD profileNameLength = ARRAYSIZE(profileName);
        const LONG profileStatus = RegEnumKeyExW(
            languageKey, profileIndex++, profileName, &profileNameLength,
            nullptr, nullptr, nullptr, nullptr);
        if (profileStatus == ERROR_NO_MORE_ITEMS) break;
        if (profileStatus != ERROR_SUCCESS) break;
        ++profileCount;
      }
      RegCloseKey(languageKey);
      std::wcout << L"[DIAG] " << roots[rootIndex].second
                 << L" language key " << languageName
                 << L" contains " << std::dec << profileCount
                 << L" profile keys\n";
    }
    RegCloseKey(languageRoot);
  }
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

bool ReadEnabledProfiles(std::array<bool, 5>* enabledProfiles, LANGID languageId) {
  if (!enabledProfiles ||
      (languageId != TEXTSERVICE_LANGID &&
       languageId != ENGLISH_COMPAT_TEXTSERVICE_LANGID)) return false;
  enabledProfiles->fill(false);

  ITfInputProcessorProfiles* profiles = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || !profiles) {
    std::wcerr << L"[FAIL] Could not create ITfInputProcessorProfiles. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << L"\n";
    return false;
  }

  bool success = true;
  for (size_t index = 0; index < kProfileGuids.size(); ++index) {
    BOOL enabled = FALSE;
    hr = profiles->IsEnabledLanguageProfile(
        suborno::tsf::SubornoTSFCLSID, languageId,
        *kProfileGuids[index], &enabled);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Could not query enabled state for profile "
                 << index << L". HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(hr) << L"\n";
      success = false;
      break;
    }
    (*enabledProfiles)[index] = enabled != FALSE;
  }

  profiles->Release();
  return success;
}

bool EnabledProfilesMatch(const std::array<bool, 5>& expected, LANGID languageId) {
  std::array<bool, 5> actual{};
  if (!ReadEnabledProfiles(&actual, languageId)) return false;
  if (actual == expected) return true;

  std::wcerr << L"[FAIL] Unexpected per-user TSF enabled-profile state. Actual:";
  for (const bool value : actual) std::wcerr << L" " << (value ? L"1" : L"0");
  std::wcerr << L" expected:";
  for (const bool value : expected) std::wcerr << L" " << (value ? L"1" : L"0");
  std::wcerr << L"\n";
  return false;
}

void PrintResult(const wchar_t* label, HRESULT hr) {
  std::wcout << label << L" HRESULT=0x" << std::hex
             << static_cast<unsigned long>(hr) << std::dec << L"\n";
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 2) {
    std::wcerr << L"Usage: suborno_tsf_unregister_failure_test.exe <failure-test-dll>\n";
    return 2;
  }

  const HRESULT initializeResult =
      CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(initializeResult)) {
    std::wcerr << L"[FAIL] CoInitializeEx. HRESULT=0x" << std::hex
               << static_cast<unsigned long>(initializeResult) << L"\n";
    return 1;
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
    // Start by repairing the exact orphaned per-user state seen on the user's
    // PC and reproduced by CI: machine COM/CTF keys may be absent while
    // IsEnabledLanguageProfile still reports all five Suborno profiles TRUE.
    HRESULT hr = unregisterServer();
    PrintResult(L"[INFO] Initial cleanup of orphaned Suborno TSF user profiles", hr);
    if (FAILED(hr) ||
        !ComRegistrationMatches(false) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Initial unregister did not clear stale Suborno profile state before test registration.\n";
      break;
    }
    std::wcout << L"[PASS] Initial cleanup cleared any orphaned Suborno per-user TSF profiles.\n";

    hr = registerServer();
    PrintResult(L"[INFO] Test-only TSF registration", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Could not register the failure-test TSF DLL.\n";
      break;
    }
    registrationMayRemain = true;
    PrintProfileRegistrationDiagnostics();

    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] New registration did not enable all five Bengali profiles and five hidden en-US aliases.\n";
      break;
    }
    std::wcout << L"[PASS] Five Bengali profiles and five hidden en-US aliases are registered and enabled.\n";

    if (!SetFailureMode(L"profiles")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected profile-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Profile failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Atomic all-profile unregister failure changed TSF enabled state or COM registration.\n";
      break;
    }
    std::wcout << L"[PASS] Profile failure propagated; all profiles and COM registration stayed intact and retryable.\n";

    if (!SetFailureMode(L"categories")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected category-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Category failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Category failure did not preserve COM registration after all TSF profiles were disabled and unregistered.\n";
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Successful retry left COM registration or enabled Suborno profiles behind.\n";
      break;
    }

    std::wcout << L"[PASS] Failure-injection test verified error propagation, partial cleanup, and successful retry.\n";

    hr = unregisterServer();
    PrintResult(L"[INFO] Repeated unregister after successful cleanup", hr);
    if (FAILED(hr) ||
        !ComRegistrationMatches(false) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Repeated unregister was not idempotent in COM, registry, and enabled TSF state.\n";
      break;
    }

    std::wcout << L"[PASS] Repeated unregister after cleanup is idempotent.\n";

    // Recreate registration, then simulate the user's reported interrupted
    // repair: delete only the machine CTF TIP owner tree while leaving the
    // COM server and current-user enabled-profile state behind. Unregistration
    // must still ask TSF to remove every profile, not trust the deleted HKLM
    // tree as proof that no profiles remain.
    hr = registerServer();
    PrintResult(L"[INFO] Re-register before orphaned-profile regression", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Could not prepare orphaned-profile regression registration.\n";
      break;
    }
    registrationMayRemain = true;
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{true, true, true, true, true}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Could not verify that all five TSF profiles were enabled before simulating the orphaned CTF/TIP tree.\n";
      break;
    }

    const LONG deleteTipStatus = RegDeleteTreeW(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\CTF\\TIP\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}");
    if (deleteTipStatus != ERROR_SUCCESS) {
      std::wcerr << L"[FAIL] Could not simulate the missing CTF TIP owner tree. Win32="
                 << deleteTipStatus << L"\n";
      break;
    }
    if (!ComRegistrationMatches(true)) {
      std::wcerr << L"[FAIL] Removing the TIP owner tree unexpectedly removed COM registration.\n";
      break;
    }

    hr = unregisterServer();
    PrintResult(L"[INFO] Unregister after CTF TIP owner tree deletion", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Unregistration failed after the HKLM TIP owner tree was deleted.\n";
      break;
    }
    registrationMayRemain = false;
    if (!ComRegistrationMatches(false) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, TEXTSERVICE_LANGID) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}, ENGLISH_COMPAT_TEXTSERVICE_LANGID)) {
      std::wcerr << L"[FAIL] Unregistration did not completely remove Suborno TSF catalog, machine registry, and per-user enabled profiles after the HKLM TIP owner tree was deleted.\n";
      break;
    }

    std::wcout << L"[PASS] Orphaned per-user TSF profile state was removed even with the HKLM TIP owner tree missing.\n";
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
