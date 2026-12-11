// SPDX-License-Identifier: GPL-3.0-or-later
// Windows integration smoke test for the installed Suborno TSF profiles.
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

struct ProfileTestCase {
  const GUID* profile;
  const wchar_t* name;
  const char* input;
  const wchar_t* expected;
};

LRESULT CALLBACK HostWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  return DefWindowProcW(hwnd, message, wParam, lParam);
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

int VerifyDefaultProfileActivation() {
  const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(comResult)) {
    std::cerr << "[FAIL] Default-profile verification CoInitializeEx HRESULT=0x"
              << std::hex << static_cast<unsigned long>(comResult) << "\\n";
    return 1;
  }

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT result = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(result) || !profileManager) {
    std::cerr << "[FAIL] Could not create ITfInputProcessorProfileMgr for first-launch verification.\\n";
    if (profileManager) profileManager->Release();
    CoUninitialize();
    return 1;
  }

  TF_INPUTPROCESSORPROFILE activeProfile{};
  result = profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
  const bool isDefaultProfileActive =
      SUCCEEDED(result) && result != S_FALSE &&
      activeProfile.langid == suborno::tsf::TEXTSERVICE_LANGID &&
      IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) &&
      IsEqualGUID(activeProfile.guidProfile, suborno::tsf::GuidProfileBornoPhonetic);

  profileManager->Release();
  CoUninitialize();

  if (!isDefaultProfileActive) {
    std::cerr << "[FAIL] First launch did not activate the Suborno Borno Phonetic profile. HRESULT=0x"
              << std::hex << static_cast<unsigned long>(result)
              << ", active CLSID=0x" << activeProfile.clsid.Data1
              << ", active profile=0x" << activeProfile.guidProfile.Data1 << "\\n";
    return 1;
  }

  std::cout << "[PASS] First launch activated Suborno Borno Phonetic for the current Windows session.\\n";
  return 0;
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


bool SetImeEnabledForCurrentUser(bool enabled) {
  HKEY settingsKey = nullptr;
  const LONG createResult = RegCreateKeyExW(
      HKEY_CURRENT_USER, SUBORNO_REG_KEY, 0, nullptr, REG_OPTION_NON_VOLATILE,
      KEY_SET_VALUE, nullptr, &settingsKey, nullptr);
  if (createResult != ERROR_SUCCESS || !settingsKey) {
    std::cerr << "[FAIL] Could not open Suborno settings registry key: "
              << createResult << '\n';
    if (settingsKey) RegCloseKey(settingsKey);
    return false;
  }

  const DWORD value = enabled ? 1u : 0u;
  const LONG writeResult = RegSetValueExW(
      settingsKey, L"ImeEnabled", 0, REG_DWORD,
      reinterpret_cast<const BYTE*>(&value), static_cast<DWORD>(sizeof(value)));
  const LONG closeResult = RegCloseKey(settingsKey);
  if (writeResult != ERROR_SUCCESS || closeResult != ERROR_SUCCESS) {
    std::cerr << "[FAIL] Could not update ImeEnabled setting. write="
              << writeResult << ", close=" << closeResult << '\n';
    return false;
  }
  return true;
}

bool RunLiveSettingsRefreshTest(HWND editControl, HKL keyboardLayout) {
  const std::wstring initialText = ReadControlText(editControl);
  if (initialText != L"আমি ") {
    std::cerr << "[FAIL] Live settings test requires the committed Borno baseline.\n";
    return false;
  }

  if (!SetImeEnabledForCurrentUser(false)) {
    SetImeEnabledForCurrentUser(true);
    return false;
  }
  if (!SendText("test ", keyboardLayout)) {
    SetImeEnabledForCurrentUser(true);
    std::cerr << "[FAIL] Could not send raw input while IME was disabled.\n";
    return false;
  }
  PumpMessages(350);
  const std::wstring disabledText = ReadControlText(editControl);
  if (disabledText != L"আমি test ") {
    SetImeEnabledForCurrentUser(true);
    std::cerr << "[FAIL] External IME disable was not applied before TSF key classification.\n";
    return false;
  }

  if (!SetImeEnabledForCurrentUser(true)) {
    SetImeEnabledForCurrentUser(true);
    return false;
  }
  if (!SendText("ami ", keyboardLayout)) {
    std::cerr << "[FAIL] Could not send phonetic input after external IME re-enable.\n";
    return false;
  }
  PumpMessages(500);
  const std::wstring enabledText = ReadControlText(editControl);
  if (enabledText != L"আমি test আমি ") {
    std::cerr << "[FAIL] External IME re-enable was not applied in OnTestKeyDown.\n";
    return false;
  }

  std::cout << "[PASS] External IME disable/enable refreshed before TSF key classification.\n";
  return true;
}

bool RunProfileTest(ITfInputProcessorProfileMgr* profileManager,
                    HWND hostWindow,
                    HWND editControl,
                    HKL keyboardLayout,
                    const ProfileTestCase& testCase) {
  // Reset the text store and establish the target editor focus before changing
  // the active TSF profile. Resetting Rich Edit after profile activation can
  // transiently change its TSF document manager and move the key sink to the
  // background while the smoke test is sending input.
  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  const BOOL initialForegroundRequest = SetForegroundWindow(hostWindow);
  SetFocus(editControl);
  PumpMessages(100);
  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    std::cerr << "[FAIL] Test editor did not receive foreground keyboard focus before "
              << "profile activation. SetForegroundWindow="
              << (initialForegroundRequest ? 1 : 0)
              << ", foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow
              << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    return false;
  }

  const HRESULT activationResult = profileManager->ActivateProfile(
      TF_PROFILETYPE_INPUTPROCESSOR,
      TEXTSERVICE_LANGID,
      suborno::tsf::SubornoTSFCLSID,
      *testCase.profile,
      nullptr,
      TF_IPPMF_FORPROCESS | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
  if (FAILED(activationResult) || activationResult == S_FALSE) {
    std::wcerr << L"[FAIL] Activate profile " << testCase.name
               << L", HRESULT=0x" << std::hex
               << static_cast<unsigned long>(activationResult) << L"\n";
    return false;
  }

  PumpMessages(250);

  TF_INPUTPROCESSORPROFILE activeProfile{};
  const HRESULT activeProfileResult =
      profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
  if (FAILED(activeProfileResult) || activeProfileResult == S_FALSE ||
      !IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) ||
      !IsEqualGUID(activeProfile.guidProfile, *testCase.profile)) {
    std::wcerr << L"[FAIL] Active profile mismatch for " << testCase.name
               << L", HRESULT=0x" << std::hex
               << static_cast<unsigned long>(activeProfileResult)
               << L", active CLSID=" << activeProfile.clsid.Data1
               << L", active profile=" << activeProfile.guidProfile.Data1 << L"\n";
    return false;
  }

  // Reassert focus only if profile activation actually moved it. Avoid
  // SetActiveWindow here: SetForegroundWindow + child SetFocus are sufficient.
  if (GetForegroundWindow() != hostWindow) SetForegroundWindow(hostWindow);
  if (GetFocus() != editControl) SetFocus(editControl);
  PumpMessages(100);
  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    std::cerr << "[FAIL] Test editor lost foreground keyboard focus after profile "
              << "activation. foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow
              << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    return false;
  }

  if (!SendText(testCase.input, keyboardLayout)) {
    std::cerr << "[FAIL] SendInput for input " << testCase.input
              << ", GetLastError=" << GetLastError() << '\n';
    return false;
  }

  PumpMessages(500);
  const std::wstring actual = ReadControlText(editControl);
  if (actual != testCase.expected) {
    DumpServiceDiagnostics();
    std::cerr << "[FAIL] input=" << testCase.input << " expected-utf16:";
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

  std::cout << "[PASS] " << testCase.input << '\n';
  return true;
}

}  // namespace

int wmain(int argc, wchar_t* argv[]) {
  if (argc == 2 && std::wstring(argv[1]) == L"--verify-default-profile") {
    return VerifyDefaultProfileActivation();
  }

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
      WS_EX_TOOLWINDOW, kHostWindowClass, L"Suborno TSF Input Smoke Test",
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

  const std::array<ProfileTestCase, 5> testCases = {{
      {&suborno::tsf::GuidProfileBornoPhonetic, L"Borno Phonetic", "ami ", L"আমি "},
      {&suborno::tsf::GuidProfileAvroPhonetic, L"Avro Phonetic", "bangla ", L"বাংলা "},
      {&suborno::tsf::GuidProfileKhipro, L"Khipro", "baxla ", L"বাংলা "},
      {&suborno::tsf::GuidProfileNational, L"National", "hfQVf ", L"বাংলা "},
      {&suborno::tsf::GuidProfileProbhat, L"Probhat", "baLla ", L"বাংলা "},
  }};

  SetForegroundWindow(hostWindow);
  SetFocus(editControl);
  PumpMessages(350);

  bool passed = true;
  for (size_t index = 0; index < testCases.size(); ++index) {
    if (!RunProfileTest(profileManager, hostWindow, editControl, keyboardLayout,
                        testCases[index])) {
      passed = false;
      break;
    }
    if (index == 0 && !RunLiveSettingsRefreshTest(editControl, keyboardLayout)) {
      passed = false;
      break;
    }
  }

  profileManager->Release();
  DestroyWindow(hostWindow);
  FreeLibrary(richEditModule);
  CoUninitialize();

  if (passed) {
    std::cout << "[PASS] All five installed TSF profiles typed into Rich Edit 4.1.\n";
    exitCode = 0;
  }
  return exitCode;
}
