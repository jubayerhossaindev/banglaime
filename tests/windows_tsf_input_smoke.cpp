// SPDX-License-Identifier: GPL-3.0-or-later
// Windows integration smoke test for the installed Suborno TSF profiles.
// Requires an interactive Windows input desktop; returns 77 when none is available.

#define _RICHEDIT_VER 0x0800
#include "../src/tsf/Globals.h"

#include <richedit.h>
#include <oleauto.h>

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

void DumpTsfThreadState() {
  HMODULE loadedTextService = GetModuleHandleW(L"SubornoTSF.dll");
  if (loadedTextService) {
    wchar_t modulePath[MAX_PATH]{};
    const DWORD modulePathLength =
        GetModuleFileNameW(loadedTextService, modulePath, ARRAYSIZE(modulePath));
    std::wcerr << L"[DIAG] SubornoTSF.dll loaded at "
               << (modulePathLength > 0 ? modulePath : L"<path unavailable>") << L"\n";
  } else {
    std::cerr << "[DIAG] SubornoTSF.dll is not loaded in the smoke-test process.\n";
  }

  ITfThreadMgr* threadManager = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfThreadMgr, reinterpret_cast<void**>(&threadManager));
  if (FAILED(hr) || !threadManager) {
    std::cerr << "[DIAG] CoCreateInstance(CLSID_TF_ThreadMgr) failed: 0x"
              << std::hex << static_cast<unsigned long>(hr) << std::dec << '\n';
    return;
  }

  TfClientId diagnosticClientId = TF_CLIENTID_NULL;
  hr = threadManager->Activate(&diagnosticClientId);
  if (FAILED(hr)) {
    std::cerr << "[DIAG] ITfThreadMgr::Activate failed: 0x"
              << std::hex << static_cast<unsigned long>(hr) << std::dec << '\n';
    threadManager->Release();
    return;
  }

  ITfKeystrokeMgr* keystrokeManager = nullptr;
  hr = threadManager->QueryInterface(IID_ITfKeystrokeMgr,
                                     reinterpret_cast<void**>(&keystrokeManager));
  if (SUCCEEDED(hr) && keystrokeManager) {
    CLSID foregroundClsid = CLSID_NULL;
    const HRESULT foregroundResult = keystrokeManager->GetForeground(&foregroundClsid);
    std::cerr << "[DIAG] KeystrokeMgr foreground HRESULT=0x" << std::hex
              << static_cast<unsigned long>(foregroundResult)
              << " CLSID.Data1=0x" << foregroundClsid.Data1 << std::dec << '\n';
    keystrokeManager->Release();
  } else {
    std::cerr << "[DIAG] ITfKeystrokeMgr unavailable: 0x"
              << std::hex << static_cast<unsigned long>(hr) << std::dec << '\n';
  }

  ITfDocumentMgr* documentManager = nullptr;
  hr = threadManager->GetFocus(&documentManager);
  std::cerr << "[DIAG] ITfThreadMgr::GetFocus HRESULT=0x"
            << std::hex << static_cast<unsigned long>(hr) << std::dec
            << ", documentManager=" << documentManager << '\n';

  if (SUCCEEDED(hr) && documentManager) {
    ITfContext* context = nullptr;
    const HRESULT contextResult = documentManager->GetTop(&context);
    std::cerr << "[DIAG] ITfDocumentMgr::GetTop HRESULT=0x"
              << std::hex << static_cast<unsigned long>(contextResult) << std::dec
              << ", context=" << context << '\n';
    if (SUCCEEDED(contextResult) && context) {
      ITfCompartmentMgr* compartmentManager = nullptr;
      const HRESULT compartmentManagerResult =
          context->QueryInterface(IID_ITfCompartmentMgr,
                                  reinterpret_cast<void**>(&compartmentManager));
      std::cerr << "[DIAG] Context ITfCompartmentMgr HRESULT=0x"
                << std::hex << static_cast<unsigned long>(compartmentManagerResult)
                << std::dec << '\n';
      if (SUCCEEDED(compartmentManagerResult) && compartmentManager) {
        const std::array<GUID, 2> compartmentGuids = {
            GUID_COMPARTMENT_KEYBOARD_DISABLED,
            GUID_COMPARTMENT_EMPTYCONTEXT,
        };
        const std::array<const char*, 2> compartmentNames = {
            "KEYBOARD_DISABLED", "EMPTYCONTEXT",
        };
        for (size_t index = 0; index < compartmentGuids.size(); ++index) {
          ITfCompartment* compartment = nullptr;
          const HRESULT getResult =
              compartmentManager->GetCompartment(compartmentGuids[index], &compartment);
          VARIANT value{};
          VariantInit(&value);
          const HRESULT valueResult =
              SUCCEEDED(getResult) && compartment ? compartment->GetValue(&value) : getResult;
          std::cerr << "[DIAG] " << compartmentNames[index]
                    << " get=0x" << std::hex << static_cast<unsigned long>(getResult)
                    << " value=0x" << static_cast<unsigned long>(valueResult)
                    << std::dec << " vt=" << value.vt;
          if (value.vt == VT_I4) std::cerr << " lVal=" << value.lVal;
          std::cerr << '\n';
          VariantClear(&value);
          if (compartment) compartment->Release();
        }
        compartmentManager->Release();
      }
      context->Release();
    }
    documentManager->Release();
  }

  threadManager->Deactivate();
  threadManager->Release();
}

bool RunProfileTest(ITfInputProcessorProfileMgr* profileManager,
                    HWND hostWindow,
                    HWND editControl,
                    HKL keyboardLayout,
                    const ProfileTestCase& testCase) {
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

  SetWindowTextW(editControl, L"");
  SendMessageW(editControl, EM_SETSEL, 0, 0);
  const BOOL foregroundRequested = SetForegroundWindow(hostWindow);
  SetActiveWindow(hostWindow);
  SetFocus(editControl);
  PumpMessages(100);
  if (GetForegroundWindow() != hostWindow || GetFocus() != editControl) {
    std::cerr << "[FAIL] Test editor did not receive foreground keyboard focus. "
              << "SetForegroundWindow=" << (foregroundRequested ? 1 : 0)
              << ", foreground=" << GetForegroundWindow()
              << ", host=" << hostWindow
              << ", focus=" << GetFocus()
              << ", edit=" << editControl << '\n';
    return false;
  }

  DumpTsfThreadState();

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

int wmain() {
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
  for (const auto& testCase : testCases) {
    if (!RunProfileTest(profileManager, hostWindow, editControl, keyboardLayout, testCase)) {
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
