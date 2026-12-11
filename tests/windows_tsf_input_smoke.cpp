// SPDX-License-Identifier: GPL-3.0-or-later
// Windows integration smoke test for the installed Suborno TSF profiles.
// Requires an interactive Windows input desktop; returns 77 when none is available.

#define _RICHEDIT_VER 0x0800
#include "../src/tsf/Globals.h"

#include <richedit.h>

#include <array>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int kSkipExitCode = 77;
constexpr wchar_t kHostWindowClass[] = L"SubornoTsfInputSmokeHost";

struct LayoutTestCase {
  DWORD layoutId;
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
              << std::hex << static_cast<unsigned long>(comResult) << "\n";
    return 1;
  }

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT result = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(result) || !profileManager) {
    std::cerr << "[FAIL] Could not create ITfInputProcessorProfileMgr for first-launch verification.\n";
    if (profileManager) profileManager->Release();
    CoUninitialize();
    return 1;
  }

  TF_INPUTPROCESSORPROFILE activeProfile{};
  result = profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
  const bool isDefaultProfileActive =
      SUCCEEDED(result) && result != S_FALSE &&
      activeProfile.langid == TEXTSERVICE_LANGID &&
      IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) &&
      IsEqualGUID(activeProfile.guidProfile, suborno::tsf::GuidProfileBornoPhonetic);

  profileManager->Release();
  CoUninitialize();

  if (!isDefaultProfileActive) {
    std::cerr << "[FAIL] First launch did not activate the Suborno Borno Phonetic profile. HRESULT=0x"
              << std::hex << static_cast<unsigned long>(result)
              << ", active CLSID=0x" << activeProfile.clsid.Data1
              << ", active profile=0x" << activeProfile.guidProfile.Data1 << "\n";
    return 1;
  }

  std::cout << "[PASS] First launch activated Suborno Borno Phonetic for the current Windows session.\n";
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

bool SetCurrentLayoutForCurrentUser(DWORD layoutId) {
  HKEY settingsKey = nullptr;
  const LONG createResult = RegCreateKeyExW(
      HKEY_CURRENT_USER, SUBORNO_REG_KEY, 0, nullptr, REG_OPTION_NON_VOLATILE,
      KEY_SET_VALUE, nullptr, &settingsKey, nullptr);
  if (createResult != ERROR_SUCCESS || !settingsKey) {
    std::cerr << "[FAIL] Could not open Suborno settings to select layout: "
              << createResult << '\n';
    if (settingsKey) RegCloseKey(settingsKey);
    return false;
  }

  const LONG writeResult = RegSetValueExW(
      settingsKey, L"CurrentLayout", 0, REG_DWORD,
      reinterpret_cast<const BYTE*>(&layoutId), static_cast<DWORD>(sizeof(layoutId)));
  const LONG closeResult = RegCloseKey(settingsKey);
  if (writeResult != ERROR_SUCCESS || closeResult != ERROR_SUCCESS) {
    std::cerr << "[FAIL] Could not select internal Suborno layout. write="
              << writeResult << ", close=" << closeResult << '\n';
    return false;
  }
  return true;
}

bool VerifySingleSubornoProfile(ITfInputProcessorProfileMgr* profileManager) {
  if (!profileManager) return false;

  TF_INPUTPROCESSORPROFILE activeProfile{};
  HRESULT result = profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
  if (FAILED(result) || result == S_FALSE ||
      activeProfile.langid != TEXTSERVICE_LANGID ||
      !IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) ||
      !IsEqualGUID(activeProfile.guidProfile, suborno::tsf::GuidProfileBornoPhonetic)) {
    std::cerr << "[FAIL] The only active Suborno profile is not selected. HRESULT=0x"
              << std::hex << static_cast<unsigned long>(result)
              << ", active CLSID=0x" << activeProfile.clsid.Data1
              << ", active profile=0x" << activeProfile.guidProfile.Data1 << '\n';
    return false;
  }

  IEnumTfInputProcessorProfiles* enumerator = nullptr;
  result = profileManager->EnumProfiles(TEXTSERVICE_LANGID, &enumerator);
  if (FAILED(result) || !enumerator) {
    std::cerr << "[FAIL] Could not enumerate English-US input profiles. HRESULT=0x"
              << std::hex << static_cast<unsigned long>(result) << '\n';
    if (enumerator) enumerator->Release();
    return false;
  }

  size_t subornoProfileCount = 0;
  bool hasOnlyExpectedSubornoProfile = true;
  TF_INPUTPROCESSORPROFILE profile{};
  ULONG fetched = 0;
  while ((result = enumerator->Next(1, &profile, &fetched)) == S_OK && fetched == 1) {
    if (IsEqualCLSID(profile.clsid, suborno::tsf::SubornoTSFCLSID)) {
      ++subornoProfileCount;
      if (!IsEqualGUID(profile.guidProfile, suborno::tsf::GuidProfileBornoPhonetic)) {
        hasOnlyExpectedSubornoProfile = false;
      }
    }
    fetched = 0;
  }
  enumerator->Release();

  if (FAILED(result) || subornoProfileCount != 1 || !hasOnlyExpectedSubornoProfile) {
    std::cerr << "[FAIL] Expected exactly one registered Suborno profile under English-US; found "
              << subornoProfileCount << ", enumeration HRESULT=0x"
              << std::hex << static_cast<unsigned long>(result) << '\n';
    return false;
  }
  return true;
}

bool EstablishSingleSubornoProfile(ITfInputProcessorProfileMgr* profileManager,
                                   HWND hostWindow,
                                   HWND editControl,
                                   HKL keyboardLayout) {
  if (!SetCurrentLayoutForCurrentUser(1)) return false;

  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  const BOOL foregroundRequested = SetForegroundWindow(hostWindow);
  SetFocus(editControl);
  PumpMessages(100);
  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    std::cerr << "[FAIL] Test editor did not receive focus before single-profile activation. "
              << "SetForegroundWindow=" << (foregroundRequested ? 1 : 0)
              << ", foreground=" << GetForegroundWindow()
              << ", focus=" << GetFocus() << ", edit=" << editControl << '\n';
    return false;
  }

  const HRESULT activationResult = profileManager->ActivateProfile(
      TF_PROFILETYPE_INPUTPROCESSOR,
      TEXTSERVICE_LANGID,
      suborno::tsf::SubornoTSFCLSID,
      suborno::tsf::GuidProfileBornoPhonetic,
      nullptr,
      TF_IPPMF_FORPROCESS | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
  if (FAILED(activationResult) || activationResult == S_FALSE) {
    std::cerr << "[FAIL] Could not activate the single Suborno IME profile. HRESULT=0x"
              << std::hex << static_cast<unsigned long>(activationResult) << '\n';
    return false;
  }

  PumpMessages(250);
  if (!VerifySingleSubornoProfile(profileManager)) return false;

  if (GetForegroundWindow() != hostWindow) SetForegroundWindow(hostWindow);
  if (GetFocus() != editControl) SetFocus(editControl);
  PumpMessages(100);
  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    std::cerr << "[FAIL] Editor lost foreground focus after Suborno profile activation. "
              << "foreground=" << GetForegroundWindow()
              << ", focus=" << GetFocus() << ", edit=" << editControl << '\n';
    return false;
  }

  if (!SendText("ami ", keyboardLayout)) {
    std::cerr << "[FAIL] Could not type the initial Borno layout. GetLastError="
              << GetLastError() << '\n';
    return false;
  }
  PumpMessages(500);
  if (ReadControlText(editControl) != L"আমি ") {
    DumpServiceDiagnostics();
    std::cerr << "[FAIL] The single Suborno profile did not produce the Borno baseline.\n";
    return false;
  }

  std::cout << "[PASS] One Suborno TSF profile activated under English (United States).\n";
  return true;
}

bool RunInternalLayoutTest(ITfInputProcessorProfileMgr* profileManager,
                           HWND hostWindow,
                           HWND editControl,
                           HKL keyboardLayout,
                           const LayoutTestCase& testCase) {
  if (!SetCurrentLayoutForCurrentUser(testCase.layoutId)) return false;

  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  if (!SetForegroundWindow(hostWindow)) {
    std::wcerr << L"[FAIL] Could not focus editor for internal layout "
               << testCase.name << L'\n';
    return false;
  }
  SetFocus(editControl);
  PumpMessages(150);

  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    std::wcerr << L"[FAIL] Editor lost focus while selecting internal layout "
               << testCase.name << L'\n';
    return false;
  }
  if (!VerifySingleSubornoProfile(profileManager)) return false;

  if (!SendText(testCase.input, keyboardLayout)) {
    std::wcerr << L"[FAIL] SendInput for internal layout " << testCase.name
               << L", GetLastError=" << GetLastError() << L'\n';
    return false;
  }

  PumpMessages(500);
  const std::wstring actual = ReadControlText(editControl);
  if (actual != testCase.expected) {
    DumpServiceDiagnostics();
    std::wcerr << L"[FAIL] Internal layout " << testCase.name
               << L" input " << testCase.input << L" expected UTF-16:";
    for (const wchar_t* codeUnit = testCase.expected; *codeUnit != L'\0'; ++codeUnit) {
      std::wcerr << L" 0x" << std::hex
                 << static_cast<unsigned int>(static_cast<unsigned short>(*codeUnit));
    }
    std::wcerr << std::dec << L" actual UTF-16 (" << actual.size() << L"):";
    for (const wchar_t codeUnit : actual) {
      std::wcerr << L" 0x" << std::hex
                 << static_cast<unsigned int>(static_cast<unsigned short>(codeUnit));
    }
    std::wcerr << std::dec << L'\n';
    return false;
  }

  if (!VerifySingleSubornoProfile(profileManager)) return false;
  std::wcout << L"[PASS] Internal " << testCase.name
             << L" layout typed through the same Suborno profile.\n";
  return true;
}


int ScaleOskDimension(int logicalPixels, UINT dpi) {
  return MulDiv(logicalPixels, static_cast<int>(dpi), 96);
}

bool GetOskKeyClientCenter(HWND oskWindow, UINT dpi, size_t rowIndex,
                           size_t keyIndex, POINT& center) {
  static const std::array<std::vector<int>, 5> rowWidths = {{
      {100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 150},
      {150, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100},
      {175, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 175},
      {225, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 225},
      {150, 1150, 150},
  }};
  if (rowIndex >= rowWidths.size() || keyIndex >= rowWidths[rowIndex].size()) return false;

  const int marginX = ScaleOskDimension(14, dpi);
  const int titleHeight = ScaleOskDimension(36, dpi);
  const int rowHeight = ScaleOskDimension(38, dpi);
  const int rowGap = ScaleOskDimension(5, dpi);
  const int keyGap = ScaleOskDimension(4, dpi);
  const int unitWidth = ScaleOskDimension(44, dpi);
  const int rowsTotalWidth = MulDiv(1450, unitWidth, 100) + keyGap * 13;
  const int availableWidth =
      rowsTotalWidth - (static_cast<int>(rowWidths[rowIndex].size()) - 1) * keyGap;
  const int pillY = titleHeight + ScaleOskDimension(4, dpi);
  const int rowsStartY =
      pillY + ScaleOskDimension(28, dpi) + ScaleOskDimension(8, dpi);

  int x = marginX;
  for (size_t index = 0; index <= keyIndex; ++index) {
    const int width = index + 1 == rowWidths[rowIndex].size()
                          ? marginX + rowsTotalWidth - x
                          : MulDiv(availableWidth, rowWidths[rowIndex][index], 1450);
    if (index == keyIndex) {
      center.x = x + width / 2;
      center.y = rowsStartY + static_cast<int>(rowIndex) * (rowHeight + rowGap) +
                 rowHeight / 2;
      return true;
    }
    x += width + keyGap;
  }
  (void)oskWindow;
  return false;
}

bool SendOskMouseClick(HWND oskWindow, POINT clientPoint) {
  POINT screenPoint{clientPoint.x, clientPoint.y};
  if (!ClientToScreen(oskWindow, &screenPoint) ||
      !SetCursorPos(screenPoint.x, screenPoint.y)) {
    std::cerr << "[FAIL] Could not position the mouse over the OSK key. GetLastError="
              << GetLastError() << '\n';
    return false;
  }

  INPUT mouseDown{};
  mouseDown.type = INPUT_MOUSE;
  mouseDown.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
  INPUT mouseUp{};
  mouseUp.type = INPUT_MOUSE;
  mouseUp.mi.dwFlags = MOUSEEVENTF_LEFTUP;
  const UINT downSent = SendInput(1, &mouseDown, sizeof(INPUT));
  const UINT upSent = SendInput(1, &mouseUp, sizeof(INPUT));
  if (downSent != 1 || upSent != 1) {
    std::cerr << "[FAIL] Could not click the OSK window. down=" << downSent
              << ", up=" << upSent << ", GetLastError=" << GetLastError() << '\n';
    return false;
  }
  return true;
}

bool StopSubornoHost(const std::wstring& installedExe) {
  std::wstring commandLine = L"\"" + installedExe + L"\" --quit";
  STARTUPINFOW startupInfo{};
  startupInfo.cb = sizeof(startupInfo);
  PROCESS_INFORMATION processInfo{};
  if (!CreateProcessW(installedExe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0,
                      nullptr, nullptr, &startupInfo, &processInfo)) {
    return FindWindowW(L"SubornoIME_TrayHostWindow", nullptr) == nullptr;
  }

  CloseHandle(processInfo.hThread);
  const DWORD waitResult = WaitForSingleObject(processInfo.hProcess, 20000);
  DWORD exitCode = 1;
  if (waitResult == WAIT_OBJECT_0) GetExitCodeProcess(processInfo.hProcess, &exitCode);
  CloseHandle(processInfo.hProcess);
  return waitResult == WAIT_OBJECT_0 && exitCode == 0 &&
         FindWindowW(L"SubornoIME_TrayHostWindow", nullptr) == nullptr;
}

bool RunOskInputSmoke(HWND hostWindow, HWND editControl, const std::wstring& installedExe) {
  if (installedExe.empty()) {
    std::cerr << "[FAIL] OSK smoke test requires the installed Suborno.exe path.\n";
    return false;
  }
  if (!SetCurrentLayoutForCurrentUser(1) || !SetImeEnabledForCurrentUser(true)) {
    std::cerr << "[FAIL] Could not configure Borno Phonetic before the OSK smoke test.\n";
    return false;
  }

  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  if (!SetForegroundWindow(hostWindow)) {
    std::cerr << "[FAIL] Could not foreground the OSK smoke-test editor.\n";
    return false;
  }
  SetFocus(editControl);
  PumpMessages(150);

  std::wstring commandLine = L"\"" + installedExe + L"\" --osk";
  STARTUPINFOW startupInfo{};
  startupInfo.cb = sizeof(startupInfo);
  PROCESS_INFORMATION processInfo{};
  if (!CreateProcessW(installedExe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0,
                      nullptr, nullptr, &startupInfo, &processInfo)) {
    std::cerr << "[FAIL] Could not launch Suborno.exe --osk. GetLastError="
              << GetLastError() << '\n';
    return false;
  }
  CloseHandle(processInfo.hThread);
  CloseHandle(processInfo.hProcess);

  HWND oskWindow = nullptr;
  const ULONGLONG deadline = GetTickCount64() + 10000;
  while (GetTickCount64() < deadline) {
    oskWindow = FindWindowW(L"SubornoOnScreenKeyboard", L"Suborno On-Screen Keyboard");
    if (oskWindow && IsWindowVisible(oskWindow)) break;
    PumpMessages(10);
  }
  if (!oskWindow || !IsWindowVisible(oskWindow)) {
    StopSubornoHost(installedExe);
    std::cerr << "[FAIL] Suborno On-Screen Keyboard did not appear after --osk.\n";
    return false;
  }

  // This is the same focus arrangement as a user typing into an editor with
  // the non-activating topmost OSK visible.
  if (!SetForegroundWindow(hostWindow)) {
    StopSubornoHost(installedExe);
    std::cerr << "[FAIL] Could not restore the Rich Edit target after showing the OSK.\n";
    return false;
  }
  SetFocus(editControl);
  PumpMessages(100);
  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    StopSubornoHost(installedExe);
    std::cerr << "[FAIL] Showing the OSK stole focus from the target Rich Edit control.\n";
    return false;
  }

  UINT dpi = GetDpiForWindow(oskWindow);
  if (dpi == 0) dpi = 96;
  const std::array<std::pair<size_t, size_t>, 4> keyPositions = {{
      {2, 1},  // A
      {3, 7},  // M
      {1, 8},  // I
      {4, 1},  // Space
  }};
  for (const auto& [row, column] : keyPositions) {
    POINT keyCenter{};
    if (!GetOskKeyClientCenter(oskWindow, dpi, row, column, keyCenter) ||
        !SendOskMouseClick(oskWindow, keyCenter)) {
      StopSubornoHost(installedExe);
      return false;
    }
    PumpMessages(180);
    if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
      StopSubornoHost(installedExe);
      std::cerr << "[FAIL] An OSK mouse click stole focus from the target editor.\n";
      return false;
    }
  }

  PumpMessages(400);
  const std::wstring actual = ReadControlText(editControl);
  const bool typedCorrectly = actual == L"আমি ";
  if (!typedCorrectly) {
    std::cerr << "[FAIL] OSK mouse clicks did not type through the active TSF profile. "
              << "Expected Bengali 'আমি ', actual UTF-16 length=" << actual.size() << '\n';
  } else {
    std::cout << "[PASS] OSK mouse clicks typed 'আমি ' into the previously focused Rich Edit control.\n";
  }

  const bool stopped = StopSubornoHost(installedExe);
  if (!stopped) {
    std::cerr << "[FAIL] Suborno tray host did not shut down cleanly after the OSK smoke test.\n";
    return false;
  }
  return typedCorrectly;
}

}  // namespace

int wmain(int argc, wchar_t* argv[]) {
  std::wstring installedExecutablePath;
  if (argc == 3 && std::wstring(argv[1]) == L"--osk-smoke") {
    installedExecutablePath = argv[2];
  }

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

  const std::array<LayoutTestCase, 5> testCases = {{
      {1, L"Borno Phonetic", "ami ", L"আমি "},
      {3, L"Avro Phonetic", "bangla ", L"বাংলা "},
      {2, L"Khipro", "baxla ", L"বাংলা "},
      {5, L"National (Jatiyo)", "hfQVf ", L"বাংলা "},
      {6, L"Probhat", "baLla ", L"বাংলা "},
  }};

  SetForegroundWindow(hostWindow);
  SetFocus(editControl);
  PumpMessages(350);

  bool passed = EstablishSingleSubornoProfile(
      profileManager, hostWindow, editControl, keyboardLayout);
  if (passed) {
    passed = RunLiveSettingsRefreshTest(editControl, keyboardLayout);
  }
  for (size_t index = 1; passed && index < testCases.size(); ++index) {
    passed = RunInternalLayoutTest(
        profileManager, hostWindow, editControl, keyboardLayout, testCases[index]);
  }
  if (passed && !installedExecutablePath.empty()) {
    passed = RunOskInputSmoke(hostWindow, editControl, installedExecutablePath);
  }

  profileManager->Release();
  DestroyWindow(hostWindow);
  FreeLibrary(richEditModule);
  CoUninitialize();

  if (passed) {
    std::cout << "[PASS] All five internal Suborno layouts typed through one English-US TSF profile.\n";
    exitCode = 0;
  }
  return exitCode;
}
