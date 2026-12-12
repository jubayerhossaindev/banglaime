// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// CI-only integration test for TSF unregister failure propagation and retry.
// The injected test DLL is never included in the release installer.

#include "../src/tsf/Globals.h"

#include <array>
#include <iostream>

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

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr) || !profileManager) {
    std::wcerr << L"[FAIL] Could not create TSF profile manager. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << L"\n";
    return false;
  }

  IEnumTfInputProcessorProfiles* enumerator = nullptr;
  hr = profileManager->EnumProfiles(TEXTSERVICE_LANGID, &enumerator);
  if (FAILED(hr) || !enumerator) {
    std::wcerr << L"[FAIL] Could not enumerate TSF profiles. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(hr) << L"\n";
    if (enumerator) enumerator->Release();
    profileManager->Release();
    return false;
  }

  bool succeeded = true;
  while (true) {
    TF_INPUTPROCESSORPROFILE profile{};
    ULONG fetched = 0;
    hr = enumerator->Next(1, &profile, &fetched);
    if (hr == S_FALSE) break;
    if (FAILED(hr) || fetched != 1) {
      std::wcerr << L"[FAIL] TSF profile enumeration failed. HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      succeeded = false;
      break;
    }

    if (profile.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR ||
        profile.langid != TEXTSERVICE_LANGID ||
        !IsEqualCLSID(profile.clsid, suborno::tsf::SubornoTSFCLSID)) {
      continue;
    }

    for (size_t index = 0; index < kProfileGuids.size(); ++index) {
      if (IsEqualGUID(profile.guidProfile, *kProfileGuids[index])) {
        (*registeredProfiles)[index] = true;
        break;
      }
    }
  }

  enumerator->Release();
  profileManager->Release();
  return succeeded;
}

bool ProfilesMatch(const std::array<bool, 5>& expected) {
  std::array<bool, 5> actual{};
  if (!ReadRegisteredProfiles(&actual)) return false;
  if (actual == expected) return true;

  std::wcerr << L"[FAIL] Unexpected registered TSF profile state. Actual:";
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
        !ProfilesMatch({false, false, false, false, false})) {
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
        !ProfilesMatch({true, true, true, true, true})) {
      std::wcerr << L"[FAIL] Test-only DLL did not register COM and all five profiles.\n";
      break;
    }
    std::wcout << L"[PASS] Failure-test DLL registered all five English (US) TSF profiles.\n";

    if (!SetFailureMode(L"profiles")) break;
    hr = unregisterServer();
    PrintResult(L"[INFO] Injected profile-unregister failure", hr);
    if (hr != E_ACCESSDENIED) {
      std::wcerr << L"[FAIL] Profile failure injection did not propagate E_ACCESSDENIED.\n";
      break;
    }
    if (!ComRegistrationMatches(true) ||
        !ProfilesMatch({true, false, false, false, false})) {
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
        !ProfilesMatch({false, false, false, false, false})) {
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
        !ProfilesMatch({false, false, false, false, false})) {
      std::wcerr << L"[FAIL] Successful retry left COM or TSF profiles registered.\n";
      break;
    }

    std::wcout << L"[PASS] Failure-injection test verified error propagation, partial cleanup, and successful retry.\n";

    hr = unregisterServer();
    PrintResult(L"[INFO] Repeated unregister after successful cleanup", hr);
    if (FAILED(hr) ||
        !ComRegistrationMatches(false) ||
        !ProfilesMatch({false, false, false, false, false})) {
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
