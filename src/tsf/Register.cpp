// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF Register.cpp (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Private.h"
#include "Globals.h"
#include "Define.h"
#include "RegKey.h"

#include <array>
#include <cstdio>
#include <string>

namespace suborno::tsf {

void WriteTsfRegistrationDiagnostic(const char* stage, HRESULT status) {
  wchar_t temporaryDirectory[MAX_PATH + 1] = {};
  const DWORD directoryLength =
      GetTempPathW(static_cast<DWORD>(std::size(temporaryDirectory)), temporaryDirectory);
  if (directoryLength == 0 || directoryLength >= std::size(temporaryDirectory)) {
    return;
  }

  std::wstring logPath(temporaryDirectory, directoryLength);
  logPath += L"Suborno-TSF-Registration.log";
  HANDLE logFile = CreateFileW(logPath.c_str(), FILE_APPEND_DATA,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (logFile == INVALID_HANDLE_VALUE) {
    return;
  }

  char line[192] = {};
  const int lineLength = sprintf_s(
      line, "%s HRESULT=0x%08lX\r\n", stage,
      static_cast<unsigned long>(status));
  if (lineLength > 0) {
    DWORD bytesWritten = 0;
    WriteFile(logFile, line, static_cast<DWORD>(lineLength), &bytesWritten, nullptr);
  }
  CloseHandle(logFile);
}

namespace {

// Windows SDK category GUIDs are exported extern const objects, not constexpr values.
// Register only non-keyboard TSF support categories. Suborno deliberately does
// not register GUID_TFCAT_TIP_KEYBOARD or any language profile, so Windows keeps
// its built-in keyboard list unchanged.
const std::array<GUID, 6> kSupportCategories = {
    GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
    GUID_TFCAT_TIPCAP_SECUREMODE,
    GUID_TFCAT_TIPCAP_COMLESS,
    GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
};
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

BOOL RemoveAllWindowsInputProfiles() {
  // Keep COM registration for cleanup and compatibility, but never publish a
  // Suborno language profile to Windows. Enumerating first makes clean installs
  // idempotent: do not call UnregisterProfile when this CLSID has no profiles.
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  const HRESULT createResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  WriteTsfRegistrationDiagnostic("ProfileManager.CoCreateInstance", createResult);
  if (FAILED(createResult) || !profileManager) {
    return FALSE;
  }

  IEnumTfInputProcessorProfiles* profileEnumerator = nullptr;
  const HRESULT enumerateResult = profileManager->EnumProfiles(0, &profileEnumerator);
  WriteTsfRegistrationDiagnostic("ProfileManager.EnumProfiles", enumerateResult);
  if (FAILED(enumerateResult) || !profileEnumerator) {
    profileManager->Release();
    return FALSE;
  }

  bool hasSubornoProfile = false;
  for (;;) {
    TF_INPUTPROCESSORPROFILE profile{};
    ULONG fetchedCount = 0;
    const HRESULT nextResult = profileEnumerator->Next(1, &profile, &fetchedCount);
    if (nextResult == S_FALSE) {
      break;
    }
    if (FAILED(nextResult) || fetchedCount != 1) {
      WriteTsfRegistrationDiagnostic("ProfileEnumerator.Next", nextResult);
      profileEnumerator->Release();
      profileManager->Release();
      return FALSE;
    }
    if (IsEqualCLSID(profile.clsid, SubornoTSFCLSID)) {
      hasSubornoProfile = true;
    }
  }

  profileEnumerator->Release();
  if (!hasSubornoProfile) {
    WriteTsfRegistrationDiagnostic("ProfileRemoval.NoSubornoProfiles", S_FALSE);
    profileManager->Release();
    return TRUE;
  }

  const HRESULT unregisterResult = profileManager->UnregisterProfile(
      SubornoTSFCLSID, 0, GUID_NULL, TF_URP_ALLPROFILES);
  WriteTsfRegistrationDiagnostic("ProfileManager.UnregisterProfile", unregisterResult);
  profileManager->Release();
  return SUCCEEDED(unregisterResult) ? TRUE : FALSE;
}

void UnregisterProfiles() {
  ITfInputProcessorProfileMgr* profileManager = nullptr;
  const HRESULT createResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(createResult) || !profileManager) {
    return;
  }

  profileManager->UnregisterProfile(
      SubornoTSFCLSID, 0, GUID_NULL, TF_URP_ALLPROFILES);
  profileManager->Release();
}

BOOL RegisterCategories() {
  ITfCategoryMgr* pCatMgr = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfCategoryMgr, reinterpret_cast<void**>(&pCatMgr));
  if (FAILED(hr) || !pCatMgr) {
    return FALSE;
  }

  // Remove the keyboard category left by previous Suborno builds.
  pCatMgr->UnregisterCategory(
      SubornoTSFCLSID, GUID_TFCAT_TIP_KEYBOARD, SubornoTSFCLSID);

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
  pCatMgr->UnregisterCategory(
      SubornoTSFCLSID, GUID_TFCAT_TIP_KEYBOARD, SubornoTSFCLSID);
  for (const GUID& guid : kSupportCategories) {
    pCatMgr->UnregisterCategory(SubornoTSFCLSID, guid, SubornoTSFCLSID);
  }
  pCatMgr->Release();
}

}  // namespace suborno::tsf
