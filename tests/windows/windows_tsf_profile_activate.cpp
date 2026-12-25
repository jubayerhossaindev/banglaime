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
// not a TSF profile choice. Unknown/missing values and saved Borno (1,
// no longer offered) fall back to Avro, the product default.
suborno::engine::LayoutId ReadLayoutFromRegistry() {
  DWORD value = 0;
  DWORD bytes = sizeof(value);
  if (RegGetValueW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, L"CurrentLayout", RRF_RT_REG_DWORD, nullptr,
                   &value, &bytes) != ERROR_SUCCESS) {
    return suborno::engine::LayoutId::AvroPhonetic;
  }
  switch (value) {
  case 1:
    return suborno::engine::LayoutId::AvroPhonetic;
  case 2:
    return suborno::engine::LayoutId::Khipro;
  case 3:
    return suborno::engine::LayoutId::AvroPhonetic;
  case 5:
    return suborno::engine::LayoutId::National;
  case 6:
    return suborno::engine::LayoutId::Probhat;
  default:
    return suborno::engine::LayoutId::AvroPhonetic;
  }
}

bool ParseHoldDuration(int argc, wchar_t **argv, DWORD *holdMilliseconds,
                       bool *noActivate) noexcept {
  *holdMilliseconds = 0;
  *noActivate = false;
  int index = 2;
  if (index < argc && std::wcscmp(argv[index], L"--no-activate") == 0) {
    *noActivate = true;
    ++index;
  }
  if (index == argc)
    return true;
  if (argc - index != 2 || std::wcscmp(argv[index], L"--hold-ms") != 0)
    return false;

  wchar_t *end = nullptr;
  const unsigned long parsed = std::wcstoul(argv[index + 1], &end, 10);
  if (end == argv[index + 1] || *end != L'\0' || parsed < 1000UL || parsed > 300000UL) {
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
// A verifier/activator thread with no window and no message pump can
// keep reporting the previous (US) profile: TSF applies the session
// input-language/profile change through the thread's message queue and
// focus handling, and a bare GetActiveProfile in a fresh console thread
// raced that delivery in CI (registered 0x0845 PASS, fresh thread still
// type 0x2 / LANGID 0x0409). Owning a real (non-activating) window,
// taking focus in this thread and pumping messages gives TSF the same
// delivery path a desktop app thread has. The exact-identity check
// itself is unchanged and S_FALSE is still never a pass.
struct StaWindow {
  HWND hwnd = nullptr;
  // CI #1179: the activator process (pid=1120) took the foreground from
  // WordPad (pid=952); returning foreground to WordPad then delivered
  // OnSetFocus(background) + Deactivate in the target thread. With
  // --no-activate the STA window is WS_EX_NOACTIVATE (a top-level window
  // with this style cannot be activated / get focus, Microsoft Learn
  // extended window styles) and SetFocus is skipped, so the already
  // foreground target app stays foreground throughout activation.
  explicit StaWindow(bool noActivate = false) noexcept {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = DefWindowProcW;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"SubornoTsfProfileActivateStaWindow";
    RegisterClassW(&windowClass); // ERROR_CLASS_ALREADY_EXISTS is fine.
    const DWORD exStyle = noActivate ? (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW) : 0;
    hwnd = CreateWindowExW(exStyle, windowClass.lpszClassName, L"Suborno TSF verifier", WS_POPUP, 0,
                           0, 1, 1, nullptr, nullptr, windowClass.hInstance, nullptr);
    if (hwnd != nullptr) {
      ShowWindow(hwnd, SW_SHOWNOACTIVATE);
      if (!noActivate) {
        SetFocus(hwnd);
      }
    }
  }
  ~StaWindow() {
    if (hwnd != nullptr) {
      DestroyWindow(hwnd);
    }
  }
  StaWindow(const StaWindow &) = delete;
  StaWindow &operator=(const StaWindow &) = delete;
};
} // namespace

int wmain(int argc, wchar_t **argv) {
  // Earliest flushed diagnostic: CI #1168 saw this process alive for
  // 20s with completely empty stdout/stderr. If even this line is
  // missing, the child never ran wmain or its std handles were not
  // delivered; if it appears, the block is after this point. Log
  // only, no behavior change.
  std::wcout << L"[DIAG] activator wmain entry pid=" << GetCurrentProcessId() << L" argc=" << argc
             << std::endl;
  const bool verifyActiveProfile = argc == 3 && std::wcscmp(argv[1], L"--verify-active") == 0;
  DWORD holdMilliseconds = 0;
  bool noActivate = false;
  if (!verifyActiveProfile && !ParseHoldDuration(argc, argv, &holdMilliseconds, &noActivate)) {
    std::wcerr << L"Usage: SubornoTsfProfileActivate.exe {PROFILE-GUID} "
                  L"[--no-activate] [--hold-ms 1000..300000]\n"
               << L"       SubornoTsfProfileActivate.exe --verify-active "
                  L"{PROFILE-GUID}\n";
    return 2;
  }

  const HRESULT apartmentResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  std::wcout << L"[DIAG] activator CoInitializeEx(STA) hr=0x" << std::hex
             << static_cast<unsigned long>(apartmentResult) << std::dec << std::endl;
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

    // No-activate: a verifier that takes focus steals foreground from
    // the target app and its return delivered Deactivate in CI #1174.
    // The query is read-only and needs no focus.
    const StaWindow staWindow(true);
    std::wcout << L"[DIAG] verifier window hwnd=0x" << std::hex
               << reinterpret_cast<uintptr_t>(staWindow.hwnd) << std::dec << L" focus=0x"
               << std::hex << reinterpret_cast<uintptr_t>(GetFocus()) << std::dec << L"\n"
               << std::flush;
    PumpStaMessagesFor(250);
    TF_INPUTPROCESSORPROFILE activeProfile{};
    HRESULT queryResult = E_UNEXPECTED;
    constexpr DWORD requiredFlags = TF_IPP_FLAG_ACTIVE | TF_IPP_FLAG_ENABLED;
    bool expectedProfileIsActive = false;
    // Bounded retry while pumping: the session profile change is
    // delivered asynchronously to this fresh thread, so one immediate
    // query can still show the US layout. Every attempt must satisfy
    // the full exact identity; retrying never weakens the check.
    for (int attempt = 1; attempt <= 40 && !expectedProfileIsActive; ++attempt) {
      activeProfile = TF_INPUTPROCESSORPROFILE{};
      queryResult = profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
      expectedProfileIsActive =
          queryResult == S_OK && activeProfile.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR &&
          activeProfile.langid == TEXTSERVICE_LANGID &&
          IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) &&
          IsEqualGUID(activeProfile.guidProfile, suborno::tsf::GuidProfileSuborno) &&
          IsEqualGUID(activeProfile.catid, GUID_TFCAT_TIP_KEYBOARD) &&
          (activeProfile.dwFlags & requiredFlags) == requiredFlags;
      std::wcout << L"[DIAG] verifier attempt=" << std::dec << attempt << L" hr=0x" << std::hex
                 << static_cast<unsigned long>(queryResult) << L" type=0x"
                 << activeProfile.dwProfileType << L" langid=0x" << activeProfile.langid
                 << L" flags=0x" << activeProfile.dwFlags << std::dec << L"\n"
                 << std::flush;
      if (!expectedProfileIsActive) {
        PumpStaMessagesFor(100);
      }
    }
    profileManager->Release();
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
  const StaWindow staWindow(noActivate);
  DWORD foregroundPid = 0;
  if (HWND foreground = GetForegroundWindow()) {
    GetWindowThreadProcessId(foreground, &foregroundPid);
  }
  std::wcout << L"[DIAG] activator window hwnd=0x" << std::hex
             << reinterpret_cast<uintptr_t>(staWindow.hwnd) << std::dec << L" noActivate="
             << (noActivate ? 1 : 0) << L" foregroundPid=" << foregroundPid << L" activatorPid="
             << GetCurrentProcessId() << L"\n"
             << std::flush;
  PumpStaMessagesFor(250);
  // Explicit activation sequence: switch the current input language to
  // Bangla (0x0845) before ActivateProfile (ActivateLayoutProfile
  // repeats this immediately before its ActivateProfile call, after
  // enable + InstallLayoutOrTip + SetDefaultLayoutOrTip). Logged, not
  // fatal here: the verified activation result below is the gate.
  std::wcout << L"[DIAG] activator before ChangeCurrentLanguage(0x0845)" << std::endl;
  const HRESULT languageHr = suborno::tsf::ChangeCurrentLanguageToSuborno();
  std::wcout << L"[DIAG] activator ChangeCurrentLanguage(0x0845) hr=0x" << std::hex
             << static_cast<unsigned long>(languageHr) << std::dec << L"\n"
             << std::flush;
  std::wcout << L"[DIAG] activator before ActivateLayoutProfile layout="
             << static_cast<unsigned long>(layout) << std::endl;
  hr = suborno::tsf::ActivateLayoutProfile(layout, true, true, true);
  std::wcout << L"[DIAG] activator ActivateLayoutProfile hr=0x" << std::hex
             << static_cast<unsigned long>(hr) << std::dec << std::endl;
  PumpStaMessagesFor(250);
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
