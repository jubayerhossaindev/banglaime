// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// CI diagnostic using the same profile activation API as the Top Bar.
#include "../src/tsf/Globals.h"
#include "../src/tsf/ProfileActivation.h"
#include <msctf.h>
#include <array>
#include <cwchar>
#include <iostream>

namespace {
struct Entry {
  const GUID* guid;
  suborno::engine::LayoutId layout;
  const wchar_t* name;
};

constexpr std::array<Entry, 5> profiles = {{
    {&suborno::tsf::GuidProfileSuborno, suborno::engine::LayoutId::BornoPhonetic, L"Borno Phonetic"},
    {&suborno::tsf::GuidProfileAvroPhonetic, suborno::engine::LayoutId::AvroPhonetic, L"Avro Phonetic"},
    {&suborno::tsf::GuidProfileKhipro, suborno::engine::LayoutId::Khipro, L"Khipro"},
    {&suborno::tsf::GuidProfileNational, suborno::engine::LayoutId::National, L"National (Jatiyo)"},
    {&suborno::tsf::GuidProfileProbhat, suborno::engine::LayoutId::Probhat, L"Probhat"},
}};

bool ParseHoldDuration(int argc, wchar_t** argv, DWORD* holdMilliseconds) noexcept {
  *holdMilliseconds = 0;
  if (argc == 2) return true;
  if (argc != 4 || std::wcscmp(argv[2], L"--hold-ms") != 0) return false;

  wchar_t* end = nullptr;
  const unsigned long parsed = std::wcstoul(argv[3], &end, 10);
  if (end == argv[3] || *end != L'\0' || parsed < 1000UL || parsed > 300000UL) {
    return false;
  }
  *holdMilliseconds = static_cast<DWORD>(parsed);
  return true;
}

void PumpStaMessagesFor(DWORD durationMilliseconds) noexcept {
  const ULONGLONG deadline = GetTickCount64() + durationMilliseconds;
  bool keepRunning = true;
  while (keepRunning) {
    const ULONGLONG now = GetTickCount64();
    if (now >= deadline) break;
    const ULONGLONG remaining = deadline - now;
    const DWORD waitMilliseconds =
        static_cast<DWORD>(remaining > 250ULL ? 250ULL : remaining);

    MsgWaitForMultipleObjectsEx(0, nullptr, waitMilliseconds, QS_ALLINPUT,
                                MWMO_INPUTAVAILABLE);
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT) {
        keepRunning = false;
        break;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  }
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
  const bool verifyActiveProfile =
      argc == 3 && std::wcscmp(argv[1], L"--verify-active") == 0;
  const bool verifyRestoreActiveProfile =
      argc == 2 && std::wcscmp(argv[1], L"--verify-restore-active") == 0;
  DWORD holdMilliseconds = 0;
  if (!verifyActiveProfile && !verifyRestoreActiveProfile &&
      !ParseHoldDuration(argc, argv, &holdMilliseconds)) {
    std::wcerr << L"Usage: SubornoTsfProfileActivate.exe {PROFILE-GUID} [--hold-ms 1000..300000]\n"
               << L"       SubornoTsfProfileActivate.exe --verify-active {PROFILE-GUID}\n"
               << L"       SubornoTsfProfileActivate.exe --verify-restore-active\n";
    return 2;
  }

  const HRESULT apartmentResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(apartmentResult)) {
    std::wcerr << L"FAIL: STA COM initialization HRESULT=0x" << std::hex
               << static_cast<unsigned long>(apartmentResult) << L"\n";
    return 1;
  }

  if (verifyRestoreActiveProfile) {
    HRESULT hr = S_OK;
    suborno::tsf::ActiveInputProfile before{};
    hr = suborno::tsf::CaptureActiveInputProfile(before);
    if (hr != S_OK || !before.valid) {
      std::wcerr << L"FAIL: could not capture the active Windows input profile; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      CoUninitialize();
      return 1;
    }

    hr = suborno::tsf::RestoreActiveInputProfile(before);
    if (hr != S_OK) {
      std::wcerr << L"FAIL: restoring the captured Windows input profile failed; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      CoUninitialize();
      return 1;
    }

    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&manager));
    if (FAILED(hr) || !manager) {
      std::wcerr << L"FAIL: could not query the restored input profile.\n";
      if (manager) manager->Release();
      CoUninitialize();
      return 1;
    }

    TF_INPUTPROCESSORPROFILE after{};
    const HRESULT queryResult =
        manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &after);
    manager->Release();
    const bool sameProfile =
        queryResult == S_OK &&
        before.profile.dwProfileType == after.dwProfileType &&
        before.profile.langid == after.langid &&
        IsEqualCLSID(before.profile.clsid, after.clsid) &&
        IsEqualGUID(before.profile.guidProfile, after.guidProfile) &&
        before.profile.hkl == after.hkl;
    if (!sameProfile) {
      std::wcerr << L"FAIL: exact active Windows input profile was not restored.\n";
      CoUninitialize();
      return 1;
    }

    std::wcout << L"[PASS] exact active Windows input profile capture/restore verified.\n";
    CoUninitialize();
    return 0;
  }

  GUID guid{};
  const wchar_t* guidArgument = verifyActiveProfile ? argv[2] : argv[1];
  HRESULT hr = CLSIDFromString(guidArgument, &guid);
  if (FAILED(hr)) {
    std::wcerr << L"FAIL: invalid profile GUID.\n";
    CoUninitialize();
    return 2;
  }

  const Entry* selected = nullptr;
  for (const auto& entry : profiles) {
    if (IsEqualGUID(*entry.guid, guid)) {
      selected = &entry;
      break;
    }
  }
  if (!selected) {
    std::wcerr << L"FAIL: unknown Suborno profile.\n";
    CoUninitialize();
    return 2;
  }

  if (verifyActiveProfile) {
    ITfInputProcessorProfiles* profileManager = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles,
        reinterpret_cast<void**>(&profileManager));
    if (FAILED(hr) || !profileManager) {
      std::wcerr << L"FAIL: could not create ITfInputProcessorProfiles for read-only verification; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      if (profileManager) profileManager->Release();
      CoUninitialize();
      return 1;
    }

    LANGID activeLanguageId = 0;
    GUID activeProfileGuid = GUID_NULL;
    const HRESULT queryResult = profileManager->GetActiveLanguageProfile(
        suborno::tsf::SubornoTSFCLSID, &activeLanguageId, &activeProfileGuid);
    profileManager->Release();

    const bool expectedProfileIsActive =
        queryResult == S_OK &&
        activeLanguageId == TEXTSERVICE_LANGID &&
        IsEqualGUID(activeProfileGuid, *selected->guid);
    if (!expectedProfileIsActive) {
      std::wcerr << L"FAIL: requested profile is not the active Suborno language profile. Expected "
                 << selected->name << L"; query HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(queryResult) << L"; LANGID=0x"
                 << activeLanguageId << L"\n";
      CoUninitialize();
      return 1;
    }

    std::wcout << L"[PASS] Active profile verified: " << selected->name
               << L"; LANGID=0x0409\n";
    CoUninitialize();
    return 0;
  }

  hr = suborno::tsf::ActivateLayoutProfile(selected->layout);
  if (hr != S_OK) {
    std::wcerr << L"FAIL: activation HRESULT=0x" << std::hex
               << static_cast<unsigned long>(hr) << L"\n";
    CoUninitialize();
    return 1;
  }

  std::wcout << L"PASS: " << selected->name
             << L" activated session-wide; LANGID=0x0409\n";
  if (holdMilliseconds != 0) {
    PumpStaMessagesFor(holdMilliseconds);
  }

  CoUninitialize();
  return 0;
}
