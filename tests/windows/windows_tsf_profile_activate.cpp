// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// CI diagnostic using the same profile activation API as the Top Bar.
#include "../../src/platform/windows/tsf/Globals.h"
#include <array>
#include <cwchar>
#include <iostream>
#include <iterator>
#include <msctf.h>

namespace {
struct Entry {
  const GUID *guid;
  suborno::engine::LayoutId layout;
  const wchar_t *name;
};

constexpr std::array<Entry, 5> profiles = {{
    {&suborno::tsf::GuidProfileSuborno, suborno::engine::LayoutId::BornoPhonetic,
     L"Borno Phonetic"},
    {&suborno::tsf::GuidProfileAvroPhonetic, suborno::engine::LayoutId::AvroPhonetic,
     L"Avro Phonetic"},
    {&suborno::tsf::GuidProfileKhipro, suborno::engine::LayoutId::Khipro, L"Khipro"},
    {&suborno::tsf::GuidProfileNational, suborno::engine::LayoutId::National, L"National (Jatiyo)"},
    {&suborno::tsf::GuidProfileProbhat, suborno::engine::LayoutId::Probhat, L"Probhat"},
}};

bool ParseHoldDuration(int argc, wchar_t **argv, DWORD *holdMilliseconds) noexcept {
  *holdMilliseconds = 0;
  if (argc == 2)
    return true;
  if (argc != 4 || std::wcscmp(argv[2], L"--hold-ms") != 0)
    return false;

  wchar_t *end = nullptr;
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
    if (now >= deadline)
      break;
    const ULONGLONG remaining = deadline - now;
    const DWORD waitMilliseconds = static_cast<DWORD>(remaining > 250ULL ? 250ULL : remaining);

    MsgWaitForMultipleObjectsEx(0, nullptr, waitMilliseconds, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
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
} // namespace

int wmain(int argc, wchar_t **argv) {
  const bool verifyActiveProfile = argc == 3 && std::wcscmp(argv[1], L"--verify-active") == 0;
  DWORD holdMilliseconds = 0;
  if (!verifyActiveProfile && !ParseHoldDuration(argc, argv, &holdMilliseconds)) {
    std::wcerr << L"Usage: SubornoTsfProfileActivate.exe {PROFILE-GUID} [--hold-ms 1000..300000]\n"
               << L"       SubornoTsfProfileActivate.exe --verify-active {PROFILE-GUID}\n";
    return 2;
  }

  const HRESULT apartmentResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(apartmentResult)) {
    std::wcerr << L"FAIL: STA COM initialization HRESULT=0x" << std::hex
               << static_cast<unsigned long>(apartmentResult) << L"\n";
    return 1;
  }

  GUID guid{};
  const wchar_t *guidArgument = verifyActiveProfile ? argv[2] : argv[1];
  HRESULT hr = CLSIDFromString(guidArgument, &guid);
  if (FAILED(hr)) {
    std::wcerr << L"FAIL: invalid profile GUID.\n";
    CoUninitialize();
    return 2;
  }

  const Entry *selected = nullptr;
  for (const auto &entry : profiles) {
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
    // Verify the active keyboard-category profile through the same modern TSF
    // profile-manager interface used by ActivateLayoutProfile. The legacy
    // ITfInputProcessorProfiles::GetActiveLanguageProfile query can return
    // S_FALSE/GUID_NULL here even when the active keyboard profile should be
    // inspected session-wide. Microsoft recommends ITfInputProcessorProfileMgr
    // instead of the legacy ITfInputProcessorProfiles activation/query methods.
    ITfInputProcessorProfileMgr *profileManager = nullptr;
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfileMgr,
                          reinterpret_cast<void **>(&profileManager));
    if (FAILED(hr) || !profileManager) {
      std::wcerr << L"FAIL: could not create ITfInputProcessorProfileMgr for read-only "
                    L"verification; HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(hr) << L"\n";
      if (profileManager)
        profileManager->Release();
      CoUninitialize();
      return 1;
    }

    TF_INPUTPROCESSORPROFILE activeProfile{};
    const HRESULT queryResult =
        profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
    profileManager->Release();

    constexpr DWORD requiredFlags = TF_IPP_FLAG_ACTIVE | TF_IPP_FLAG_ENABLED;
    const bool expectedProfileIsActive =
        queryResult == S_OK && activeProfile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
        activeProfile.langid == TEXTSERVICE_LANGID &&
        IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) &&
        IsEqualGUID(activeProfile.guidProfile, *selected->guid) &&
        IsEqualGUID(activeProfile.catid, GUID_TFCAT_TIP_KEYBOARD) &&
        (activeProfile.dwFlags & requiredFlags) == requiredFlags;
    if (!expectedProfileIsActive) {
      wchar_t actualClsid[40]{};
      wchar_t actualProfileGuid[40]{};
      wchar_t actualCategory[40]{};
      StringFromGUID2(activeProfile.clsid, actualClsid, static_cast<int>(std::size(actualClsid)));
      StringFromGUID2(activeProfile.guidProfile, actualProfileGuid,
                      static_cast<int>(std::size(actualProfileGuid)));
      StringFromGUID2(activeProfile.catid, actualCategory,
                      static_cast<int>(std::size(actualCategory)));
      std::wcerr << L"FAIL: requested profile is not the active Suborno keyboard profile. Expected "
                 << selected->name << L"; query HRESULT=0x" << std::hex
                 << static_cast<unsigned long>(queryResult) << L"; actual profile type=0x"
                 << activeProfile.dwProfileType << L"; LANGID=0x" << activeProfile.langid
                 << L"; CLSID=" << actualClsid << L"; profile GUID=" << actualProfileGuid
                 << L"; category=" << actualCategory << L"; flags=0x" << activeProfile.dwFlags
                 << L"\n";
      CoUninitialize();
      return 1;
    }

    std::wcout << L"[PASS] Active keyboard profile verified: " << selected->name
               << L"; LANGID=0x0409; flags=0x" << std::hex << activeProfile.dwFlags << L"\n";
    CoUninitialize();
    return 0;
  }

  hr = suborno::tsf::ActivateLayoutProfile(selected->layout);
  if (hr != S_OK) {
    std::wcerr << L"FAIL: activation HRESULT=0x" << std::hex << static_cast<unsigned long>(hr)
               << L"\n";
    CoUninitialize();
    return 1;
  }

  std::wcout << L"PASS: " << selected->name << L" activated session-wide; LANGID=0x0409\n";
  if (holdMilliseconds != 0) {
    PumpStaMessagesFor(holdMilliseconds);
  }

  CoUninitialize();
  return 0;
}
