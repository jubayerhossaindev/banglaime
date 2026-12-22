// SPDX-License-Identifier: GPL-3.0-or-later
// Windows integration smoke test for all five layouts on the single Suborno
// TSF profile ({8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}, LANGID 0x0409).
// Layouts are selected through the CurrentLayout registry value, not
// through separate per-layout TSF profiles.
// Requires an interactive Windows input desktop; returns 77 when none is available.

#define _RICHEDIT_VER 0x0800
#include "../../src/platform/windows/tsf/Globals.h"

#include <richedit.h>

#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kSkipExitCode = 77;
constexpr wchar_t kHostWindowClass[] = L"SubornoTsfInputSmokeHost";

struct LayoutTestCase {
  suborno::engine::LayoutId layout;
  const char *name;
  const char *input;
  const wchar_t *expected;
};

// Persist the layout where the TSF reads it (HKCU\Software\Suborno
// CurrentLayout + ImeEnabled) and broadcast the settings change, mirroring
// SettingsStore::Save + NotifySettingsChanged in the product.
bool SetLayoutRegistry(suborno::engine::LayoutId layout) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, SUBORNO_REG_KEY, 0, nullptr, REG_OPTION_NON_VOLATILE,
                      KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  const DWORD layoutValue = static_cast<DWORD>(layout);
  const DWORD imeEnabled = 1;
  const bool written =
      RegSetValueExW(key, L"CurrentLayout", 0, REG_DWORD,
                     reinterpret_cast<const BYTE *>(&layoutValue),
                     sizeof(layoutValue)) == ERROR_SUCCESS &&
      RegSetValueExW(key, L"ImeEnabled", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&imeEnabled),
                     sizeof(imeEnabled)) == ERROR_SUCCESS;
  RegCloseKey(key);
  if (!written)
    return false;
  const UINT message = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
  if (message != 0)
    SendNotifyMessageW(HWND_BROADCAST, message, 0, 0);
  return true;
}

LRESULT CALLBACK HostWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

int CALLBACK MatchNotoSansBengaliFont(const LOGFONTW *font, const TEXTMETRICW *, DWORD,
                                      LPARAM context) {
  if (font && context && _wcsicmp(font->lfFaceName, L"Noto Sans Bengali") == 0) {
    *reinterpret_cast<bool *>(context) = true;
    return 0;
  }
  return 1;
}

bool IsNotoSansBengaliFontInstalled() {
  HDC deviceContext = GetDC(nullptr);
  if (!deviceContext)
    return false;

  LOGFONTW filter{};
  filter.lfCharSet = DEFAULT_CHARSET;
  wcscpy_s(filter.lfFaceName, L"Noto Sans Bengali");
  bool found = false;
  EnumFontFamiliesExW(deviceContext, &filter, MatchNotoSansBengaliFont,
                      reinterpret_cast<LPARAM>(&found), 0);
  ReleaseDC(nullptr, deviceContext);
  return found;
}

void PumpMessages(DWORD durationMs) {
  const ULONGLONG deadline = GetTickCount64() + durationMs;
  do {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      if (message.message == WM_QUIT)
        return;
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    Sleep(5);
  } while (GetTickCount64() < deadline);
}

bool ActivateTestEditorFocus(HWND hostWindow, HWND editControl, BOOL *foregroundRequest = nullptr) {
  const DWORD currentThreadId = GetCurrentThreadId();
  BOOL lastForegroundRequest = FALSE;

  for (int attempt = 0; attempt < 5; ++attempt) {
    const HWND previousForeground = GetForegroundWindow();
    const DWORD previousForegroundThread =
        previousForeground ? GetWindowThreadProcessId(previousForeground, nullptr) : 0;
    const bool attachedToForeground =
        previousForegroundThread != 0 && previousForegroundThread != currentThreadId &&
        AttachThreadInput(currentThreadId, previousForegroundThread, TRUE) != FALSE;

    ShowWindow(hostWindow, SW_SHOW);
    SetWindowPos(hostWindow, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    BringWindowToTop(hostWindow);
    lastForegroundRequest = SetForegroundWindow(hostWindow);
    SetActiveWindow(hostWindow);
    SetFocus(editControl);
    PumpMessages(100);

    const bool hasEditorFocus = GetForegroundWindow() == hostWindow &&
                                GetActiveWindow() == hostWindow && GetFocus() == editControl;

    if (attachedToForeground) {
      AttachThreadInput(currentThreadId, previousForegroundThread, FALSE);
    }
    if (hasEditorFocus) {
      if (foregroundRequest)
        *foregroundRequest = lastForegroundRequest;
      return true;
    }
    Sleep(100);
  }

  if (foregroundRequest)
    *foregroundRequest = lastForegroundRequest;
  return false;
}

bool IsInteractiveInputDesktopAvailable() {
  HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
  if (!desktop)
    return false;
  CloseDesktop(desktop);
  return true;
}

INPUT MakeKeyInput(WORD virtualKey, bool keyUp) {
  INPUT input{};
  input.type = INPUT_KEYBOARD;
  input.ki.wVk = virtualKey;
  input.ki.dwFlags = keyUp ? KEYEVENTF_KEYUP : 0;
  return input;
}

bool SendVirtualKey(WORD virtualKey) {
  INPUT inputs[2] = {
      MakeKeyInput(virtualKey, false),
      MakeKeyInput(virtualKey, true),
  };
  return SendInput(2, inputs, sizeof(INPUT)) == 2;
}

bool SendAsciiCharacter(char character, HKL keyboardLayout) {
  const SHORT translated = VkKeyScanExW(static_cast<wchar_t>(character), keyboardLayout);
  if (translated == -1)
    return false;

  const BYTE modifiers = HIBYTE(translated);
  std::vector<INPUT> inputs;
  inputs.reserve(4);

  if ((modifiers & 0x01) != 0)
    inputs.push_back(MakeKeyInput(VK_LSHIFT, false));
  if ((modifiers & 0x02) != 0)
    inputs.push_back(MakeKeyInput(VK_LCONTROL, false));
  if ((modifiers & 0x04) != 0)
    inputs.push_back(MakeKeyInput(VK_LMENU, false));

  const WORD virtualKey = LOBYTE(translated);
  inputs.push_back(MakeKeyInput(virtualKey, false));
  inputs.push_back(MakeKeyInput(virtualKey, true));

  if ((modifiers & 0x04) != 0)
    inputs.push_back(MakeKeyInput(VK_LMENU, true));
  if ((modifiers & 0x02) != 0)
    inputs.push_back(MakeKeyInput(VK_LCONTROL, true));
  if ((modifiers & 0x01) != 0)
    inputs.push_back(MakeKeyInput(VK_LSHIFT, true));

  return SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) ==
         static_cast<UINT>(inputs.size());
}

// In a test-case input, ' ' is VK_SPACE, '\n' is VK_RETURN and '\b' is
// VK_BACK; every other character goes through VkKeyScanExW, which also covers
// the backslash key (VK_OEM_5 on the US layout).
bool SendText(const char *asciiText, HKL keyboardLayout) {
  for (const char *current = asciiText; *current != '\0'; ++current) {
    bool sent = false;
    switch (*current) {
    case ' ':
      sent = SendVirtualKey(VK_SPACE);
      break;
    case '\n':
      sent = SendVirtualKey(VK_RETURN);
      break;
    case '\b':
      sent = SendVirtualKey(VK_BACK);
      break;
    default:
      sent = SendAsciiCharacter(*current, keyboardLayout);
      break;
    }
    if (!sent)
      return false;
    PumpMessages(35);
  }
  return true;
}

// Rich Edit may report a forwarded Return as "\r\n" or a bare "\r" depending
// on the control version; collapse both to "\n" so the expected text pins
// exactly one newline (no lost or doubled line break) without depending on
// that representation detail.
std::wstring NormalizeNewlines(const std::wstring &text) {
  std::wstring normalized;
  normalized.reserve(text.size());
  for (size_t index = 0; index < text.size(); ++index) {
    if (text[index] == L'\r') {
      normalized.push_back(L'\n');
      if (index + 1 < text.size() && text[index + 1] == L'\n')
        ++index;
    } else {
      normalized.push_back(text[index]);
    }
  }
  return normalized;
}

std::wstring ReadControlText(HWND editControl) {
  const int textLength = GetWindowTextLengthW(editControl);
  if (textLength < 0)
    return {};

  std::wstring text(static_cast<size_t>(textLength) + 1, L'\0');
  const int copied = GetWindowTextW(editControl, text.data(), static_cast<int>(text.size()));
  if (copied < 0)
    return {};
  text.resize(static_cast<size_t>(copied));
  return text;
}

std::wstring g_diagnosticLogPath;

void ConfigureServiceDiagnostics() {
  wchar_t temporaryDirectory[MAX_PATH]{};
  const DWORD pathLength = GetTempPathW(ARRAYSIZE(temporaryDirectory), temporaryDirectory);
  if (pathLength == 0 || pathLength >= ARRAYSIZE(temporaryDirectory))
    return;

  g_diagnosticLogPath = std::wstring(temporaryDirectory) + L"SubornoTSF-activation.log";
  DeleteFileW(g_diagnosticLogPath.c_str());
  SetEnvironmentVariableW(L"SUBORNO_TSF_DIAGNOSTICS", g_diagnosticLogPath.c_str());
  std::wcerr << L"[DIAG] TSF activation log: " << g_diagnosticLogPath << L"\n";
}

void DumpServiceDiagnostics() {
  if (g_diagnosticLogPath.empty())
    return;
  HANDLE file = CreateFileW(g_diagnosticLogPath.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    std::cerr << "[DIAG] No TSF activation log was written.\n";
    return;
  }

  const DWORD fileSize = GetFileSize(file, nullptr);
  if (fileSize == INVALID_FILE_SIZE || fileSize == 0 || fileSize > 64 * 1024) {
    std::cerr << "[DIAG] TSF activation log is empty or invalid.\n";
    CloseHandle(file);
    return;
  }

  std::vector<char> contents(static_cast<size_t>(fileSize) + 1, '\0');
  DWORD bytesRead = 0;
  const BOOL readSucceeded = ReadFile(file, contents.data(), fileSize, &bytesRead, nullptr);
  CloseHandle(file);
  if (!readSucceeded) {
    std::cerr << "[DIAG] Reading TSF activation log failed: " << GetLastError() << '\n';
    return;
  }
  std::cerr << "[DIAG] TSF activation trace:\n"
            << std::string(contents.data(), static_cast<size_t>(bytesRead));
}

bool RunLayoutTest(HWND hostWindow, HWND editControl, HKL keyboardLayout,
                   ITfInputProcessorProfileMgr *profileManager, const LayoutTestCase &testCase) {
  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  BOOL foregroundRequest = FALSE;
  if (!ActivateTestEditorFocus(hostWindow, editControl, &foregroundRequest)) {
    std::cerr << "[FAIL] Test editor did not receive foreground keyboard focus for "
              << testCase.name << ". SetForegroundWindow=" << (foregroundRequest ? 1 : 0)
              << ", foreground=" << GetForegroundWindow() << ", host=" << hostWindow
              << ", active=" << GetActiveWindow() << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    return false;
  }

  if (!SetLayoutRegistry(testCase.layout)) {
    std::cerr << "[FAIL] Could not persist registry layout for " << testCase.name << ".\n";
    return false;
  }
  // Re-activate the one Suborno profile so the TSF instance picks up the
  // registry layout; deactivation is best-effort (S_FALSE when inactive).
  profileManager->DeactivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID,
                                    suborno::tsf::SubornoTSFCLSID, suborno::tsf::GuidProfileSuborno,
                                    nullptr, TF_IPPMF_FORPROCESS);
  const HRESULT activationResult = profileManager->ActivateProfile(
      TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID, suborno::tsf::SubornoTSFCLSID,
      suborno::tsf::GuidProfileSuborno, nullptr,
      TF_IPPMF_FORPROCESS | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
  if (FAILED(activationResult) || activationResult == S_FALSE) {
    std::cerr << "[FAIL] Could not activate the single Suborno TSF profile for " << testCase.name
              << ", HRESULT=0x" << std::hex << static_cast<unsigned long>(activationResult)
              << std::dec << '\n';
    DumpServiceDiagnostics();
    return false;
  }

  PumpMessages(250);
  if (!ActivateTestEditorFocus(hostWindow, editControl)) {
    std::cerr << "[FAIL] Editor lost focus after activating " << testCase.name
              << ". foreground=" << GetForegroundWindow() << ", host=" << hostWindow
              << ", active=" << GetActiveWindow() << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    DumpServiceDiagnostics();
    return false;
  }

  TF_INPUTPROCESSORPROFILE activeProfile{};
  const HRESULT activeProfileResult =
      profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
  if (FAILED(activeProfileResult) || activeProfileResult == S_FALSE ||
      activeProfile.langid != TEXTSERVICE_LANGID ||
      !IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) ||
      !IsEqualGUID(activeProfile.guidProfile, suborno::tsf::GuidProfileSuborno)) {
    std::cerr << "[FAIL] Windows did not activate the single Suborno profile for " << testCase.name
              << ". HRESULT=0x" << std::hex << static_cast<unsigned long>(activeProfileResult)
              << std::dec << '\n';
    return false;
  }

  if (!SendText(testCase.input, keyboardLayout)) {
    std::cerr << "[FAIL] SendInput for ";
    std::cerr << testCase.name;
    std::cerr << " input " << testCase.input << ", GetLastError=" << GetLastError() << '\n';
    return false;
  }

  PumpMessages(500);
  const std::wstring actual = NormalizeNewlines(ReadControlText(editControl));
  if (actual != testCase.expected) {
    DumpServiceDiagnostics();
    std::cerr << "[FAIL] layout=";
    std::cerr << testCase.name;
    std::cerr << " input=" << testCase.input << " expected-utf16:";
    for (const wchar_t *codeUnit = testCase.expected; *codeUnit != L'\0'; ++codeUnit) {
      std::cerr << " 0x" << std::hex
                << static_cast<unsigned int>(static_cast<unsigned short>(*codeUnit));
    }
    std::cerr << std::dec << " actual-utf16(" << actual.size() << "):";
    for (const wchar_t codeUnit : actual) {
      std::cerr << " 0x" << std::hex
                << static_cast<unsigned int>(static_cast<unsigned short>(codeUnit));
    }
    std::cerr << std::dec << '\n';
    return false;
  }

  std::cout << "[PASS] " << testCase.name << '\n';
  return true;
}

} // namespace

int wmain() {
  if (!IsNotoSansBengaliFontInstalled()) {
    std::cerr << "[FAIL] Noto Sans Bengali is not installed or visible to GDI.\n";
    return 1;
  }
  std::cout << "[PASS] Noto Sans Bengali font installed and visible to GDI.\n";

  if (!IsInteractiveInputDesktopAvailable()) {
    std::cout << "[SKIP] No interactive Windows input desktop is available.\n";
    return kSkipExitCode;
  }

  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(comResult)) {
    std::cerr << "[FAIL] CoInitializeEx HRESULT=0x" << std::hex
              << static_cast<unsigned long>(comResult) << "\n";
    return 1;
  }

  ConfigureServiceDiagnostics();

  int exitCode = 1;
  HMODULE richEditModule = LoadLibraryW(L"Msftedit.dll");
  if (!richEditModule) {
    std::cerr << "[FAIL] Could not load Msftedit.dll.\n";
    CoUninitialize();
    return 1;
  }

  const HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = HostWindowProc;
  windowClass.hInstance = instance;
  windowClass.lpszClassName = kHostWindowClass;
  if (!RegisterClassW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    std::cerr << "[FAIL] RegisterClassW failed: " << GetLastError() << "\n";
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  HWND hostWindow = CreateWindowExW(0, kHostWindowClass, L"Suborno TSF Input Smoke Test",
                                    WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                                    760, 260, nullptr, nullptr, instance, nullptr);
  if (!hostWindow) {
    std::cerr << "[FAIL] Could not create the TSF test host window.\n";
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  HWND editControl =
      CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
                      WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL, 8, 8, 720,
                      200, hostWindow, nullptr, instance, nullptr);
  if (!editControl) {
    std::cerr << "[FAIL] Could not create a Rich Edit 4.1 control.\n";
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  constexpr DWORD tsfStyles =
      SES_USECTF | SES_CTFALLOWEMBED | SES_CTFALLOWPROOFING | SES_CTFALLOWSMARTTAG;
  SendMessageW(editControl, EM_SETEDITSTYLE, tsfStyles, tsfStyles);
  ShowWindow(hostWindow, SW_SHOW);
  UpdateWindow(hostWindow);

  HKL keyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_ACTIVATE | KLF_NOTELLSHELL);
  if (!keyboardLayout) {
    std::cerr << "[FAIL] English (United States) keyboard layout is unavailable.\n";
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }
  ActivateKeyboardLayout(keyboardLayout, KLF_SETFORPROCESS);

  ITfInputProcessorProfileMgr *profileManager = nullptr;
  HRESULT hr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfileMgr, reinterpret_cast<void **>(&profileManager));
  if (FAILED(hr) || !profileManager) {
    std::cerr << "[FAIL] Could not create ITfInputProcessorProfileMgr.\n";
    if (profileManager)
      profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  // TSF requires the target editor to be the active foreground text store.
  BOOL activationFocusRequest = FALSE;
  if (!ActivateTestEditorFocus(hostWindow, editControl, &activationFocusRequest)) {
    std::cerr << "[FAIL] Test editor did not receive foreground keyboard focus before "
              << "single-profile activation. SetForegroundWindow="
              << (activationFocusRequest ? 1 : 0) << ", foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow << ", active=" << GetActiveWindow()
              << ", focus=" << GetFocus() << ", edit=" << editControl << '\n';
    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  const LayoutTestCase testCases[] = {
      {suborno::engine::LayoutId::BornoPhonetic, "Borno Phonetic", "ami ", L"আমি "},
      {suborno::engine::LayoutId::AvroPhonetic, "Avro Phonetic", "bangla ", L"বাংলা "},
      {suborno::engine::LayoutId::Khipro, "Khipro", "baxla ", L"বাংলা "},
      {suborno::engine::LayoutId::National, "National (Jatiyo)", "hfQVf ", L"বাংলা "},
      {suborno::engine::LayoutId::Probhat, "Probhat", "baLla ", L"বাংলা "},
      // Borno literal-backslash escaping through the real TSF composition
      // path (VK_OEM_5 translation, composition, candidate commit). Expected
      // text mirrors the engine unit cases in
      // tests/unit/phonetic/test_borno_phonetic.cpp and the spec in
      // docs/KEYBOARD_LAYOUTS.md; Avro has no such escape spec, so no Avro
      // case is pinned here.
      {suborno::engine::LayoutId::BornoPhonetic, "Borno single backslash stays literal", "ami\\ ",
       L"আমি\\ "},
      {suborno::engine::LayoutId::BornoPhonetic, "Borno double backslash escapes to ASCII",
       "english\\\\ ", L"english "},
      {suborno::engine::LayoutId::BornoPhonetic, "Borno double backslash mid-token", "a\\\\ami ",
       L"aআমি "},
      {suborno::engine::LayoutId::BornoPhonetic, "Borno backspace removes escape backslash",
       "ami\\\b ", L"আমি "},
      // Return-key forwarding: while composing (candidate window open when
      // enabled), Return must commit the selected candidate and then be
      // forwarded so the editor inserts exactly one newline. Typing after
      // the newline proves the caret landed on the next line and composition
      // resumes. A Return with no composition must pass through untouched.
      {suborno::engine::LayoutId::BornoPhonetic,
       "Borno Return commits composition and forwards newline", "ami\n", L"আমি\n"},
      {suborno::engine::LayoutId::BornoPhonetic, "Borno typing continues after forwarded Return",
       "ami\nami ", L"আমি\nআমি "},
      {suborno::engine::LayoutId::BornoPhonetic,
       "Borno Return without composition is a plain newline", "\n", L"\n"},
  };

  bool passed = true;
  for (const auto &testCase : testCases) {
    if (!RunLayoutTest(hostWindow, editControl, keyboardLayout, profileManager, testCase)) {
      passed = false;
      break;
    }
  }

  profileManager->Release();
  DestroyWindow(hostWindow);
  FreeLibrary(richEditModule);
  CoUninitialize();

  if (passed) {
    std::cout << "[PASS] All five layouts on the single Suborno TSF profile (layout from "
                 "registry), Borno backslash escaping and Return forwarding typed in Rich Edit "
                 "4.1.\n";
    exitCode = 0;
  }
  return exitCode;
}
