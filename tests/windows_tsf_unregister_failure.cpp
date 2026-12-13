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

bool ReadRegisteredProfiles(std::array<bool, 5>* registeredProfiles) {
  if (!registeredProfiles) return false;
  registeredProfiles->fill(false);

  const std::wstring profileRegistryBase =
      L"SOFTWARE\\Microsoft\\CTF\\TIP\\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}\\LanguageProfile\\0x00000409";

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

bool ProfilesMatch(const std::array<bool, 5>& expected) {
  std::array<bool, 5> actual{};
  if (!ReadRegisteredProfiles(&actual)) return false;
  if (actual == expected) return true;

  std::wcerr << L"[FAIL] Unexpected registered TSF profile state for LANGID 0x0409. Actual:";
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

bool TsfLanguageProfilesMatch(LANGID languageId,
                              size_t expectedSubornoCount) {
  ITfInputProcessorProfiles* profiles = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
  if (FAILED(hr) || !profiles) {
    std::wcerr << L"[FAIL] Could not create ITfInputProcessorProfiles for LANGID 0x"
               << std::hex << languageId << L". HRESULT=0x"
               << static_cast<unsigned long>(hr) << L"\n";
    if (profiles) profiles->Release();
    return false;
  }

  IEnumTfLanguageProfiles* enumerator = nullptr;
  hr = profiles->EnumLanguageProfiles(languageId, &enumerator);
  profiles->Release();
  if (hr == E_FAIL && expectedSubornoCount == 0 && !enumerator) {
    // TSF documents E_FAIL when the OS has no language profiles for a LANGID.
    // That is a valid empty result for the legacy Bengali LANGID 0x0845.
    std::wcout << L"[PASS] TSF reports no language-profile catalog for LANGID 0x"
               << std::hex << languageId << L".\n";
    return true;
  }
  if (FAILED(hr) || !enumerator) {
    std::wcerr << L"[FAIL] EnumLanguageProfiles failed for LANGID 0x"
               << std::hex << languageId << L". HRESULT=0x"
               << static_cast<unsigned long>(hr) << L"\n";
    if (enumerator) enumerator->Release();
    return false;
  }

  size_t actualSubornoCount = 0;
  bool success = true;
  while (true) {
    TF_LANGUAGEPROFILE profile{};
    ULONG fetched = 0;
    hr = enumerator->Next(1, &profile, &fetched);
    if (hr == S_FALSE) break;
    if (FAILED(hr) || fetched != 1) {
      std::wcerr << L"[FAIL] TSF language-profile enumeration failed for LANGID 0x"
                 << std::hex << languageId << L". HRESULT=0x"
                 << static_cast<unsigned long>(hr)
                 << L"; fetched=" << std::dec << fetched << L"\n";
      success = false;
      break;
    }

    if (IsEqualCLSID(profile.clsid, suborno::tsf::SubornoTSFCLSID)) {
      ++actualSubornoCount;
      wchar_t profileGuid[64]{};
      StringFromGUID2(profile.guidProfile, profileGuid, ARRAYSIZE(profileGuid));
      std::wcerr << L"[INFO] TSF language catalog contains Suborno profile LANGID=0x"
                 << std::hex << profile.langid << L" GUID=" << profileGuid
                 << L" active=" << std::dec << (profile.fActive ? 1 : 0) << L"\n";
    }
  }

  enumerator->Release();
  if (!success) return false;
  if (actualSubornoCount == expectedSubornoCount) return true;

  std::wcerr << L"[FAIL] Windows TSF language catalog for LANGID 0x"
             << std::hex << languageId << L" contains " << std::dec
             << actualSubornoCount << L" Suborno profile(s); expected "
             << expectedSubornoCount << L".\n";
  return false;
}

bool ReadEnabledProfiles(std::array<bool, 5>* enabledProfiles) {
  if (!enabledProfiles) return false;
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
        suborno::tsf::SubornoTSFCLSID, TEXTSERVICE_LANGID,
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

bool EnabledProfilesMatch(const std::array<bool, 5>& expected) {
  std::array<bool, 5> actual{};
  if (!ReadEnabledProfiles(&actual)) return false;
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
    if (!ComRegistrationMatches(false) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 0) || !TsfLanguageProfilesMatch(0x0845, 0))) {
      std::wcerr << L"[FAIL] CI runner already has Suborno TSF registration; refusing to overwrite it.\n";
      break;
    }

    HRESULT hr = registerServer();
    PrintResult(L"[INFO] Test-only TSF registration", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Could not register the failure-test TSF DLL.\n";
      break;
    }
    registrationMayRemain = true;

    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 5) || !TsfLanguageProfilesMatch(0x0845, 0))) {
      std::wcerr << L"[FAIL] New registration did not retain exactly five 0x0409 profiles in the Windows TSF catalog.\n";
      break;
    }
    std::wcout << L"[PASS] All five layouts registered under 0x0409.\n";

    if (!SetFailureMode(L"profiles")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected profile-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Profile failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 5) || !TsfLanguageProfilesMatch(0x0845, 0))) {
      std::wcerr << L"[FAIL] Atomic all-profile unregister failure changed TSF catalog or COM registration state.\n";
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 0) || !TsfLanguageProfilesMatch(0x0845, 0))) {
      std::wcerr << L"[FAIL] Category failure did not preserve COM registration after all TSF profiles were removed.\n";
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 0) || !TsfLanguageProfilesMatch(0x0845, 0))) {
      std::wcerr << L"[FAIL] Successful retry left COM or TSF catalog profiles registered.\n";
      break;
    }

    std::wcout << L"[PASS] Failure-injection test verified error propagation, partial cleanup, and successful retry.\n";

    hr = unregisterServer();
    PrintResult(L"[INFO] Repeated unregister after successful cleanup", hr);
    if (FAILED(hr) ||
        !ComRegistrationMatches(false) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 0) || !TsfLanguageProfilesMatch(0x0845, 0))) {
      std::wcerr << L"[FAIL] Repeated unregister was not idempotent in COM, registry, and Windows TSF catalog.\n";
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
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true})) {
      std::wcerr << L"[FAIL] Could not verify orphaned-profile regression precondition.\n";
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        !EnabledProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        (!TsfLanguageProfilesMatch(TEXTSERVICE_LANGID, 0) || !TsfLanguageProfilesMatch(0x0845, 0))) {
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
