// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// CI diagnostic using the same profile activation API as the Top Bar.
// Single-profile contract: only {8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501} is a
// valid Suborno profile GUID. The layout comes from the CurrentLayout
// registry value; the legacy per-layout GUIDs (...E502-...E505) are rejected.
#include "../../src/platform/windows/tsf/Globals.h"
#include <array>
#include <cstdint>
#include <cwchar>
#include <iostream>
#include <iterator>
#include <msctf.h>

namespace {
// Legacy per-layout profile GUIDs, kept as literals so this test still
// proves they are rejected after the product stops exporting them.
constexpr std::array<GUID, 4> kLegacyProfileGuids = {{
    {0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x02}},
    {0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x03}},
    {0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x04}},
    {0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x05}},
}};

bool IsLegacyProfileGuid(REFGUID guid) {
  for (const GUID &legacy : kLegacyProfileGuids) {
    if (IsEqualGUID(guid, legacy))
      return true;
  }
  return false;
}

// The active layout is registry state (HKCU\Software\Suborno CurrentLayout),
// not a TSF profile choice. Unknown/missing values fall back to Borno, the
// product default.
suborno::engine::LayoutId ReadLayoutFromRegistry() {
  DWORD value = 0;
  DWORD bytes = sizeof(value);
  if (RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, L"CurrentLayout", RRF_RT_REG_DWORD, nullptr,
                   &value, &bytes) != ERROR_SUCCESS) {
    return suborno::engine::LayoutId::BornoPhonetic;
  }
  switch (value) {
  case 1:
    return suborno::engine::LayoutId::BornoPhonetic;
  case 2:
    return suborno::engine::LayoutId::Khipro;
  case 3:
    return suborno::engine::LayoutId::AvroPhonetic;
  case 5:
    return suborno::engine::LayoutId::National;
  case 6:
    return suborno::engine::LayoutId::Probhat;
  default:
    return suborno::engine::LayoutId::BornoPhonetic;
  }
}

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
    std::wcerr << L"Usage: SubornoTsfProfileActivate.exe {PROFILE-GUID} "
                  L"[--hold-ms 1000..300000]\n"
               << L"       SubornoTsfProfileActivate.exe --verify-active "
                  L"{PROFILE-GUID}\n";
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

  if (!IsEqualGUID(guid, suborno::tsf::GuidProfileSuborno)) {
    if (IsLegacyProfileGuid(guid)) {
      std::wcerr << L"FAIL: legacy per-layout Suborno profile GUID; only the single "
                    L"Suborno profile (...E501) exists, layouts come from the "
                    L"registry.\n";
    } else {
      std::wcerr << L"FAIL: unknown Suborno profile.\n";
    }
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
      std::wcerr << L"FAIL: could not create ITfInputProcessorProfileMgr for "
                    L"read-only "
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
        IsEqualGUID(activeProfile.guidProfile, suborno::tsf::GuidProfileSuborno) &&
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
      std::wcerr << L"FAIL: the single Suborno profile is not the active "
                    L"keyboard profile. "
                    L"Query HRESULT=0x"
                 << std::hex << static_cast<unsigned long>(queryResult)
                 << L"; actual profile type=0x" << activeProfile.dwProfileType << L"; LANGID=0x"
                 << activeProfile.langid << L"; CLSID=" << actualClsid << L"; profile GUID="
                 << actualProfileGuid << L"; category=" << actualCategory << L"; flags=0x"
                 << activeProfile.dwFlags << L"\n";
      CoUninitialize();
      return 1;
    }

    // Forensic identity: GetActiveProfile reports the CALLING thread's
    // profile. This verifier is a separate process, so this PASS proves
    // only the verifier/default state, never a target app's TSF thread.
    HWND foreground = GetForegroundWindow();
    DWORD foregroundPid = 0;
    const DWORD foregroundTid =
        foreground ? GetWindowThreadProcessId(foreground, &foregroundPid) : 0;
    wchar_t clsidText[40]{};
    wchar_t profileText[40]{};
    StringFromGUID2(activeProfile.clsid, clsidText, static_cast<int>(std::size(clsidText)));
    StringFromGUID2(activeProfile.guidProfile, profileText,
                    static_cast<int>(std::size(profileText)));
    std::wcout << L"[DIAG] verifierPid=" << std::dec << GetCurrentProcessId() << L" verifierTid="
               << GetCurrentThreadId() << L" foregroundHwnd=0x" << std::hex
               << reinterpret_cast<uintptr_t>(foreground) << L" foregroundPid=" << std::dec
               << foregroundPid << L" foregroundTid=" << foregroundTid << L" hr=0x" << std::hex
               << static_cast<unsigned long>(queryResult) << L" type=0x"
               << activeProfile.dwProfileType << L" langid=0x" << activeProfile.langid << L" clsid="
               << clsidText << L" profileGuid=" << profileText << L" flags=0x"
               << activeProfile.dwFlags << L"\n";
    std::wcout << L"[PASS] Verifier-thread active profile is Suborno (single "
                  L"profile); this does NOT prove any target app thread"
               << L"; LANGID=0x0845; flags=0x" << std::hex << activeProfile.dwFlags << L"\n";
    CoUninitialize();
    return 0;
  }

  const suborno::engine::LayoutId layout = ReadLayoutFromRegistry();
  // Mirror the Top Bar layout switch. Since the P0 session/layout
  // separation this never runs TF_IPPMF_FORSESSION: it persists nothing
  // itself, ensures per-user enablement and the default TIP, and leaves
  // already-open application threads on their current input method.
  // Fresh application threads started afterwards inherit the default.
  // Explicit user action, mirroring a Top Bar layout click: a current
  // marker must not block default repair here (WordPad CI leg: verifier
  // saw the plain US layout, type=0x2, because this call was non-explicit).
  hr = suborno::tsf::ActivateLayoutProfile(layout, true, true, true);
  if (hr != S_OK) {
    DWORD step = 0xFFFFFFFF;
    DWORD bytes = sizeof(step);
    RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, L"DefaultTipLastResult", RRF_RT_REG_DWORD,
                 nullptr, &step, &bytes);
    std::wcerr << L"FAIL: activation HRESULT=0x" << std::hex << static_cast<unsigned long>(hr)
               << L" DefaultTipLastResult=" << std::dec << step << L"\n";
    CoUninitialize();
    return 1;
  }

  std::wcout << L"PASS: single Suborno profile enabled and default TIP ensured "
                L"(existing app threads not switched); LANGID=0x0845; "
                L"registry LayoutId="
             << static_cast<unsigned long>(layout) << std::endl;
  if (holdMilliseconds != 0) {
    PumpStaMessagesFor(holdMilliseconds);
  }

  CoUninitialize();
  return 0;
}
