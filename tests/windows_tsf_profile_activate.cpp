// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Activates one registered Suborno TSF profile for the current Windows
// desktop session so real desktop applications can be tested with SendInput.

#include "../src/tsf/Globals.h"

#include <array>
#include <iostream>

namespace {

struct ProfileEntry {
  const GUID* guid;
  const wchar_t* name;
};

constexpr std::array<ProfileEntry, 5> kProfiles = {{
    {&suborno::tsf::GuidProfileSuborno, L"Borno Phonetic"},
    {&suborno::tsf::GuidProfileAvroPhonetic, L"Avro Phonetic"},
    {&suborno::tsf::GuidProfileKhipro, L"Khipro"},
    {&suborno::tsf::GuidProfileNational, L"National (Jatiyo)"},
    {&suborno::tsf::GuidProfileProbhat, L"Probhat"},
}};

const ProfileEntry* FindProfile(REFGUID profileGuid) {
  for (const ProfileEntry& profile : kProfiles) {
    if (IsEqualGUID(*profile.guid, profileGuid)) {
      return &profile;
    }
  }
  return nullptr;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 2) {
    std::wcerr << L"Usage: suborno_tsf_profile_activate.exe {PROFILE-GUID}\n";
    return 2;
  }

  GUID profileGuid{};
  const HRESULT parseResult = CLSIDFromString(argv[1], &profileGuid);
  if (FAILED(parseResult)) {
    std::wcerr << L"FAIL: invalid TSF profile GUID. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(parseResult) << L"\n";
    return 2;
  }

  const ProfileEntry* profile = FindProfile(profileGuid);
  if (!profile) {
    std::wcerr << L"FAIL: profile GUID is not one of the five Suborno layouts.\n";
    return 2;
  }

  const HRESULT initializeResult =
      CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(initializeResult)) {
    std::wcerr << L"FAIL: CoInitializeEx. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(initializeResult) << L"\n";
    return 1;
  }

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  const HRESULT createResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles,
      nullptr,
      CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr,
      reinterpret_cast<void**>(&profileManager));

  if (FAILED(createResult) || !profileManager) {
    std::wcerr << L"FAIL: cannot create ITfInputProcessorProfileMgr. HRESULT=0x"
               << std::hex << static_cast<unsigned long>(createResult) << L"\n";
    CoUninitialize();
    return 1;
  }

  // FORSESSION activates the selected TSF profile for all threads on the
  // current desktop, including Notepad and browser processes. It does not
  // install another Windows language or change the profile's LANGID.
  const HRESULT activateResult = profileManager->ActivateProfile(
      TF_PROFILETYPE_INPUTPROCESSOR,
      TEXTSERVICE_LANGID,
      suborno::tsf::SubornoTSFCLSID,
      *profile->guid,
      nullptr,
      TF_IPPMF_FORSESSION | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);

  profileManager->Release();
  CoUninitialize();

  if (FAILED(activateResult) || activateResult == S_FALSE) {
    std::wcerr << L"FAIL: could not activate " << profile->name
               << L". HRESULT=0x" << std::hex
               << static_cast<unsigned long>(activateResult) << L"\n";
    return 1;
  }

  std::wcout << L"PASS: activated " << profile->name
             << L" for desktop session; LANGID=0x0409\n";
  return 0;
}
