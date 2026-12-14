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

void PrintResult(const wchar_t* label, HRESULT hr) {
  std::wcout << label << L" HRESULT=0x" << std::hex
             << static_cast<unsigned long>(hr) << std::dec << L"\n";
}

bool IsSystemTrayCategoryRegistered(bool* isRegistered) {
  if (!isRegistered) return false;
  *isRegistered = false;

  ITfCategoryMgr* categoryManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfCategoryMgr, reinterpret_cast<void**>(&categoryManager));
  if (FAILED(hr) || !categoryManager) {
    std::wcerr << L"[FAIL] Could not create TSF category manager. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    if (categoryManager) categoryManager->Release();
    return false;
  }

  IEnumGUID* categoryEnumerator = nullptr;
  hr = categoryManager->EnumCategoriesInItem(
      suborno::tsf::SubornoTSFCLSID, &categoryEnumerator);
  if (FAILED(hr) || !categoryEnumerator) {
    std::wcerr << L"[FAIL] Could not enumerate TSF categories. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    if (categoryEnumerator) categoryEnumerator->Release();
    categoryManager->Release();
    return false;
  }

  bool succeeded = true;
  while (true) {
    GUID category{};
    ULONG fetched = 0;
    hr = categoryEnumerator->Next(1, &category, &fetched);
    if (hr == S_FALSE) break;
    if (FAILED(hr) || fetched != 1) {
      std::wcerr << L"[FAIL] TSF category enumeration failed. HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
      succeeded = false;
      break;
    }
    if (IsEqualGUID(category, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT)) {
      *isRegistered = true;
      break;
    }
  }

  categoryEnumerator->Release();
  categoryManager->Release();
  return succeeded;
}

bool RegisterSystemTrayCategory() {
  ITfCategoryMgr* categoryManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfCategoryMgr, reinterpret_cast<void**>(&categoryManager));
  if (FAILED(hr) || !categoryManager) {
    std::wcerr << L"[FAIL] Could not create TSF category manager. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    if (categoryManager) categoryManager->Release();
    return false;
  }

  hr = categoryManager->RegisterCategory(
      suborno::tsf::SubornoTSFCLSID, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
      suborno::tsf::SubornoTSFCLSID);
  categoryManager->Release();
  if (FAILED(hr)) {
    std::wcerr << L"[FAIL] Could not seed the legacy TSF system-tray category. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    return false;
  }
  return true;
}

bool VerifySystemTrayCategoryRemoved() {
  bool isRegistered = false;
  if (!IsSystemTrayCategoryRegistered(&isRegistered)) return false;
  if (!isRegistered) return true;
  std::wcerr << L"[FAIL] The legacy TSF system-tray category is still registered.\n";
  return false;
}

bool RemoveSystemTrayCategoryForCleanup() {
  bool isRegistered = false;
  if (!IsSystemTrayCategoryRegistered(&isRegistered)) return false;
  if (!isRegistered) return true;

  ITfCategoryMgr* categoryManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfCategoryMgr, reinterpret_cast<void**>(&categoryManager));
  if (FAILED(hr) || !categoryManager) {
    std::wcerr << L"[FAIL] Could not create TSF category manager for cleanup. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    if (categoryManager) categoryManager->Release();
    return false;
  }

  hr = categoryManager->UnregisterCategory(
      suborno::tsf::SubornoTSFCLSID, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
      suborno::tsf::SubornoTSFCLSID);
  categoryManager->Release();
  if (FAILED(hr)) {
    std::wcerr << L"[FAIL] Could not remove the legacy TSF system-tray category. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << std::dec << L"\n";
    return false;
  }
  return true;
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
  bool legacyCategorySeeded = false;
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false})) {
      std::wcerr << L"[FAIL] CI runner already has Suborno TSF registration; refusing to overwrite it.\n";
      break;
    }
    if (!VerifySystemTrayCategoryRemoved()) {
      std::wcerr << L"[FAIL] CI runner already has the legacy TSF system-tray category; refusing to overwrite it.\n";
      break;
    }
    if (!RegisterSystemTrayCategory()) break;
    legacyCategorySeeded = true;

    HRESULT hr = registerServer();
    PrintResult(L"[INFO] Test-only TSF registration", hr);
    if (FAILED(hr)) {
      std::wcerr << L"[FAIL] Could not register the failure-test TSF DLL.\n";
      break;
    }
    registrationMayRemain = true;

    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, true, true, true, true})) {
      std::wcerr << L"[FAIL] New registration did not retain all five 0x0409 profiles.\n";
      break;
    }
    if (!VerifySystemTrayCategoryRemoved()) break;
    std::wcout << L"[PASS] All five layouts registered under 0x0409.\n";

    if (!SetFailureMode(L"profiles")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected profile-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Profile failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch(std::array<bool, 5>{true, false, false, false, false})) {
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false})) {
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
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false}) ||
        !VerifySystemTrayCategoryRemoved()) {
      std::wcerr << L"[FAIL] Successful retry left COM or TSF profiles registered.\n";
      break;
    }

    std::wcout << L"[PASS] Failure-injection test verified error propagation, partial cleanup, and successful retry.\n";

    hr = unregisterServer();
    PrintResult(L"[INFO] Repeated unregister after successful cleanup", hr);
    if (FAILED(hr) ||
        !ComRegistrationMatches(false) ||
        !ProfilesMatch(std::array<bool, 5>{false, false, false, false, false})) {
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
  if (legacyCategorySeeded && !RemoveSystemTrayCategoryForCleanup()) {
    std::wcerr << L"[FAIL] Could not clean up the seeded legacy TSF system-tray category.\n";
    exitCode = 1;
  }

  FreeLibrary(testDll);
  CoUninitialize();
  return exitCode;
}
