// SPDX-License-Identifier: GPL-3.0-or-later
// Windows integration smoke test for all five BornoTSF-style Suborno TSF profiles.
// Requires an interactive Windows input desktop; returns 77 when none is available.

#define _RICHEDIT_VER 0x0800
#include "../src/tsf/Globals.h"

#include <richedit.h>

#include <array>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kSkipExitCode = 77;
constexpr wchar_t kHostWindowClass[] = L"SubornoTsfInputSmokeHost";

struct LayoutTestCase {
  const GUID* profileGuid;
  const char* name;
  const char* input;
  const wchar_t* expected;
};

LRESULT CALLBACK HostWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

int CALLBACK MatchNotoSansBengaliFont(const LOGFONTW* font,
                                     const TEXTMETRICW*,
                                     DWORD,
                                     LPARAM context) {
  if (font && context &&
      _wcsicmp(font->lfFaceName, L"Noto Sans Bengali") == 0) {
    *reinterpret_cast<bool*>(context) = true;
    return 0;
  }
  return 1;
}

bool IsNotoSansBengaliFontInstalled() {
  HDC deviceContext = GetDC(nullptr);
  if (!deviceContext) return false;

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
      if (message.message == WM_QUIT) return;
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    Sleep(5);
  } while (GetTickCount64() < deadline);
}

bool ActivateTestEditorFocus(HWND hostWindow, HWND editControl,
                             BOOL* foregroundRequest = nullptr) {
  const DWORD currentThreadId = GetCurrentThreadId();
  BOOL lastForegroundRequest = FALSE;

  for (int attempt = 0; attempt < 5; ++attempt) {
    const HWND previousForeground = GetForegroundWindow();
    const DWORD previousForegroundThread =
        previousForeground ? GetWindowThreadProcessId(previousForeground, nullptr) : 0;
    const bool attachedToForeground =
        previousForegroundThread != 0 &&
        previousForegroundThread != currentThreadId &&
        AttachThreadInput(currentThreadId, previousForegroundThread, TRUE) != FALSE;

    ShowWindow(hostWindow, SW_SHOW);
    SetWindowPos(hostWindow, HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    BringWindowToTop(hostWindow);
    lastForegroundRequest = SetForegroundWindow(hostWindow);
    SetActiveWindow(hostWindow);
    SetFocus(editControl);
    PumpMessages(100);

    const bool hasEditorFocus =
        GetForegroundWindow() == hostWindow &&
        GetActiveWindow() == hostWindow &&
        GetFocus() == editControl;

    if (attachedToForeground) {
      AttachThreadInput(currentThreadId, previousForegroundThread, FALSE);
    }
    if (hasEditorFocus) {
      if (foregroundRequest) *foregroundRequest = lastForegroundRequest;
      return true;
    }
    Sleep(100);
  }

  if (foregroundRequest) *foregroundRequest = lastForegroundRequest;
  return false;
}


bool IsInteractiveInputDesktopAvailable() {
  HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
  if (!desktop) return false;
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
  if (translated == -1) return false;

  const BYTE modifiers = HIBYTE(translated);
  std::vector<INPUT> inputs;
  inputs.reserve(4);

  if ((modifiers & 0x01) != 0) inputs.push_back(MakeKeyInput(VK_LSHIFT, false));
  if ((modifiers & 0x02) != 0) inputs.push_back(MakeKeyInput(VK_LCONTROL, false));
  if ((modifiers & 0x04) != 0) inputs.push_back(MakeKeyInput(VK_LMENU, false));

  const WORD virtualKey = LOBYTE(translated);
  inputs.push_back(MakeKeyInput(virtualKey, false));
  inputs.push_back(MakeKeyInput(virtualKey, true));

  if ((modifiers & 0x04) != 0) inputs.push_back(MakeKeyInput(VK_LMENU, true));
  if ((modifiers & 0x02) != 0) inputs.push_back(MakeKeyInput(VK_LCONTROL, true));
  if ((modifiers & 0x01) != 0) inputs.push_back(MakeKeyInput(VK_LSHIFT, true));

  return SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) ==
         static_cast<UINT>(inputs.size());
}

bool SendText(const char* asciiText, HKL keyboardLayout) {
  for (const char* current = asciiText; *current != '\0'; ++current) {
    const bool sent = (*current == ' ')
                          ? SendVirtualKey(VK_SPACE)
                          : SendAsciiCharacter(*current, keyboardLayout);
    if (!sent) return false;
    PumpMessages(35);
  }
  return true;
}

std::wstring ReadControlText(HWND editControl) {
  const int textLength = GetWindowTextLengthW(editControl);
  if (textLength < 0) return {};

  std::wstring text(static_cast<size_t>(textLength) + 1, L'\0');
  const int copied = GetWindowTextW(editControl, text.data(),
                                    static_cast<int>(text.size()));
  if (copied < 0) return {};
  text.resize(static_cast<size_t>(copied));
  return text;
}

std::wstring g_diagnosticLogPath;

void ConfigureServiceDiagnostics() {
  wchar_t temporaryDirectory[MAX_PATH]{};
  const DWORD pathLength =
      GetTempPathW(ARRAYSIZE(temporaryDirectory), temporaryDirectory);
  if (pathLength == 0 || pathLength >= ARRAYSIZE(temporaryDirectory)) return;

  g_diagnosticLogPath = std::wstring(temporaryDirectory) + L"SubornoTSF-activation.log";
  DeleteFileW(g_diagnosticLogPath.c_str());
  SetEnvironmentVariableW(L"SUBORNO_TSF_DIAGNOSTICS", g_diagnosticLogPath.c_str());
  std::wcerr << L"[DIAG] TSF activation log: " << g_diagnosticLogPath << L"\n";
}

void DumpServiceDiagnostics() {
  if (g_diagnosticLogPath.empty()) return;
  HANDLE file = CreateFileW(g_diagnosticLogPath.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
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
  const BOOL readSucceeded =
      ReadFile(file, contents.data(), fileSize, &bytesRead, nullptr);
  CloseHandle(file);
  if (!readSucceeded) {
    std::cerr << "[DIAG] Reading TSF activation log failed: " << GetLastError() << '\n';
    return;
  }
  std::cerr << "[DIAG] TSF activation trace:\n"
            << std::string(contents.data(), static_cast<size_t>(bytesRead));
}


class ScopedImeEnabledOverride {
 public:
  bool Capture() {
    HKEY key = nullptr;
    const LONG openResult =
        RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0,
                      KEY_QUERY_VALUE, &key);
    if (openResult == ERROR_FILE_NOT_FOUND ||
        openResult == ERROR_PATH_NOT_FOUND) {
      captured_ = true;
      return true;
    }
    if (openResult != ERROR_SUCCESS) return false;

    DWORD valueSize = 0;
    const LONG queryResult = RegQueryValueExW(
        key, L"ImeEnabled", nullptr, &originalType_, nullptr, &valueSize);
    if (queryResult == ERROR_FILE_NOT_FOUND) {
      originalExists_ = false;
    } else if (queryResult == ERROR_SUCCESS) {
      originalExists_ = true;
      originalData_.resize(valueSize);
      if (valueSize != 0) {
        DWORD actualSize = valueSize;
        const LONG readResult = RegQueryValueExW(
            key, L"ImeEnabled", nullptr, &originalType_,
            originalData_.data(), &actualSize);
        if (readResult != ERROR_SUCCESS || actualSize != valueSize) {
          RegCloseKey(key);
          return false;
        }
      }
    } else {
      RegCloseKey(key);
      return false;
    }

    RegCloseKey(key);
    captured_ = true;
    return true;
  }

  bool Set(bool enabled) const {
    HKEY key = nullptr;
    DWORD disposition = 0;
    const LONG createResult = RegCreateKeyExW(
        HKEY_CURRENT_USER, L"Software\\Suborno", 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, &disposition);
    if (createResult != ERROR_SUCCESS) return false;

    const DWORD value = enabled ? 1U : 0U;
    const LONG setResult = RegSetValueExW(
        key, L"ImeEnabled", 0, REG_DWORD,
        reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    return setResult == ERROR_SUCCESS;
  }

  bool Restore() {
    if (!captured_) return false;
    HKEY key = nullptr;
    const LONG openResult =
        RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0,
                      KEY_SET_VALUE, &key);
    if (openResult == ERROR_FILE_NOT_FOUND ||
        openResult == ERROR_PATH_NOT_FOUND) {
      restored_ = !originalExists_;
      return restored_;
    }
    if (openResult != ERROR_SUCCESS) return false;

    LONG restoreResult = ERROR_SUCCESS;
    if (originalExists_) {
      restoreResult = RegSetValueExW(
          key, L"ImeEnabled", 0, originalType_,
          originalData_.data(),
          static_cast<DWORD>(originalData_.size()));
    } else {
      restoreResult = RegDeleteValueW(key, L"ImeEnabled");
      if (restoreResult == ERROR_FILE_NOT_FOUND) {
        restoreResult = ERROR_SUCCESS;
      }
    }
    RegCloseKey(key);
    restored_ = restoreResult == ERROR_SUCCESS;
    return restored_;
  }

  ~ScopedImeEnabledOverride() {
    if (captured_ && !restored_) Restore();
  }

 private:
  bool captured_ = false;
  bool originalExists_ = false;
  bool restored_ = false;
  DWORD originalType_ = REG_DWORD;
  std::vector<BYTE> originalData_;
};

bool RunLayoutTest(HWND hostWindow,
                   HWND editControl,
                   HKL keyboardLayout,
                   ITfInputProcessorProfileMgr* profileManager,
                   const LayoutTestCase& testCase,
                   ScopedImeEnabledOverride* imeEnabledOverride) {
  const bool verifyLiveImeEnableRefresh =
      imeEnabledOverride &&
      IsEqualGUID(*testCase.profileGuid, suborno::tsf::GuidProfileAvroPhonetic);
  if (verifyLiveImeEnableRefresh && !imeEnabledOverride->Set(false)) {
    std::cerr << "[FAIL] Could not set the pre-activation English mode for the Avro refresh regression test.\n";
    return false;
  }

  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  BOOL foregroundRequest = FALSE;
  if (!ActivateTestEditorFocus(hostWindow, editControl, &foregroundRequest)) {
    std::cerr << "[FAIL] Test editor did not receive foreground keyboard focus for "
              << testCase.name
              << ". SetForegroundWindow=" << (foregroundRequest ? 1 : 0)
              << ", foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow
              << ", active=" << GetActiveWindow()
              << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    return false;
  }

  const HRESULT activationResult = profileManager->ActivateProfile(
      TF_PROFILETYPE_INPUTPROCESSOR,
      TEXTSERVICE_LANGID,
      suborno::tsf::SubornoTSFCLSID,
      *testCase.profileGuid,
      nullptr,
      TF_IPPMF_FORPROCESS | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
  if (FAILED(activationResult) || activationResult == S_FALSE) {
    std::cerr << "[FAIL] Could not activate " << testCase.name
              << " TSF profile, HRESULT=0x" << std::hex
              << static_cast<unsigned long>(activationResult) << std::dec << '\n';
    DumpServiceDiagnostics();
    return false;
  }

  PumpMessages(250);
  if (!ActivateTestEditorFocus(hostWindow, editControl)) {
    std::cerr << "[FAIL] Editor lost focus after activating " << testCase.name
              << ". foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow
              << ", active=" << GetActiveWindow()
              << ", focus=" << GetFocus()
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
      !IsEqualGUID(activeProfile.guidProfile, *testCase.profileGuid)) {
    std::cerr << "[FAIL] Windows did not activate the requested " << testCase.name
              << " profile. HRESULT=0x" << std::hex
              << static_cast<unsigned long>(activeProfileResult) << std::dec << '\n';
    return false;
  }

  if (verifyLiveImeEnableRefresh) {
    // Simulate the Top Bar switching Bangla mode on without changing the
    // already-active Avro profile. The next key must be eaten in OnTestKeyDown.
    if (!imeEnabledOverride->Set(true)) {
      std::cerr << "[FAIL] Could not persist the live Bangla-mode transition for the Avro regression test.\n";
      return false;
    }
    std::cout << "[TEST] Avro profile remains active while ImeEnabled changes from 0 to 1.\n";
  }

  if (!SendText(testCase.input, keyboardLayout)) {
    std::cerr << "[FAIL] SendInput for ";
    std::cerr << testCase.name;
    std::cerr << " input " << testCase.input
              << ", GetLastError=" << GetLastError() << '\n';
    return false;
  }

  PumpMessages(500);
  const std::wstring actual = ReadControlText(editControl);
  if (actual != testCase.expected) {
    DumpServiceDiagnostics();
    std::cerr << "[FAIL] layout=";
    std::cerr << testCase.name;
    std::cerr << " input=" << testCase.input << " expected-utf16:";
    for (const wchar_t* codeUnit = testCase.expected; *codeUnit != L'\0'; ++codeUnit) {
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

}  // namespace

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

  HWND hostWindow = CreateWindowExW(
      0, kHostWindowClass, L"Suborno TSF Input Smoke Test",
      WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 760, 260,
      nullptr, nullptr, instance, nullptr);
  if (!hostWindow) {
    std::cerr << "[FAIL] Could not create the TSF test host window.\n";
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  HWND editControl = CreateWindowExW(
      WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
      WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
      8, 8, 720, 200, hostWindow, nullptr, instance, nullptr);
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

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr) || !profileManager) {
    std::cerr << "[FAIL] Could not create ITfInputProcessorProfileMgr.\n";
    if (profileManager) profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  // TSF requires the target editor to be the active foreground text store.
  BOOL activationFocusRequest = FALSE;
  if (!ActivateTestEditorFocus(hostWindow, editControl, &activationFocusRequest)) {
    std::cerr << "[FAIL] Test editor did not receive foreground keyboard focus before "
              << "BornoTSF-style profile activation. SetForegroundWindow="
              << (activationFocusRequest ? 1 : 0)
              << ", foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow
              << ", active=" << GetActiveWindow()
              << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    profileManager->Release();    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  const std::array<LayoutTestCase, 5> testCases = {{
      {&suborno::tsf::GuidProfileSuborno, "Borno Phonetic", "ami ", L"আমি "},
      {&suborno::tsf::GuidProfileAvroPhonetic, "Avro Phonetic", "amar ", L"আমার "},
      {&suborno::tsf::GuidProfileKhipro, "Khipro", "baxla ", L"বাংলা "},
      {&suborno::tsf::GuidProfileNational, "National (Jatiyo)", "hfQVf ", L"বাংলা "},
      {&suborno::tsf::GuidProfileProbhat, "Probhat", "baLla ", L"বাংলা "},
  }};

  ScopedImeEnabledOverride imeEnabledOverride;
  if (!imeEnabledOverride.Capture()) {
    std::cerr << "[FAIL] Could not snapshot HKCU\\Software\\Suborno\\ImeEnabled before the regression test.\n";
    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    CoUninitialize();
    return 1;
  }

  bool passed = true;
  for (const auto& testCase : testCases) {
    if (!RunLayoutTest(hostWindow, editControl, keyboardLayout,
                       profileManager, testCase, &imeEnabledOverride)) {
      passed = false;
      break;
    }
  }
  if (!imeEnabledOverride.Restore()) {
    std::cerr << "[FAIL] Could not restore the original HKCU\\Software\\Suborno\\ImeEnabled value.\n";
    passed = false;
  }

  profileManager->Release();
  DestroyWindow(hostWindow);
  FreeLibrary(richEditModule);
  CoUninitialize();

  if (passed) {
    std::cout << "[PASS] All five BornoTSF-style Suborno TSF profiles typed in Rich Edit 4.1.\n";
    exitCode = 0;
  }
  return exitCode;
}
