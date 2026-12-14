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


bool RunLayoutTest(HWND hostWindow,
                   HWND editControl,
                   HKL keyboardLayout,
                   ITfInputProcessorProfileMgr* profileManager,
                   const LayoutTestCase& testCase) {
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

  ITfInputProcessorProfileMgr* activationManager = nullptr;
  HRESULT activationManagerResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr,
      reinterpret_cast<void**>(&activationManager));
  if (FAILED(activationManagerResult) || !activationManager) {
    if (activationManager) activationManager->Release();
    std::cerr << "[FAIL] Could not create a fresh TSF activation manager for "
              << testCase.name << ", HRESULT=0x" << std::hex
              << static_cast<unsigned long>(activationManagerResult) << std::dec << '\n';
    return false;
  }
  const HRESULT activationResult = activationManager->ActivateProfile(
      TF_PROFILETYPE_INPUTPROCESSOR,
      TEXTSERVICE_LANGID,
      suborno::tsf::SubornoTSFCLSID,
      *testCase.profileGuid,
      nullptr,
      TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE);
  activationManager->Release();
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
  ITfInputProcessorProfileMgr* verificationManager = nullptr;
  const HRESULT verificationManagerResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr,
      reinterpret_cast<void**>(&verificationManager));
  if (FAILED(verificationManagerResult) || !verificationManager) {
    if (verificationManager) verificationManager->Release();
    std::cerr << "[FAIL] Could not create a fresh TSF verification manager for "
              << testCase.name << ", HRESULT=0x" << std::hex
              << static_cast<unsigned long>(verificationManagerResult) << std::dec << '\n';
    return false;
  }
  const HRESULT activeProfileResult =
      verificationManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &activeProfile);
  verificationManager->Release();
  if (FAILED(activeProfileResult) || activeProfileResult == S_FALSE ||
      activeProfile.dwProfileType != TF_PROFILETYPE_INPUTPROCESSOR ||
      activeProfile.langid != TEXTSERVICE_LANGID ||
      !IsEqualCLSID(activeProfile.clsid, suborno::tsf::SubornoTSFCLSID) ||
      !IsEqualGUID(activeProfile.guidProfile, *testCase.profileGuid)) {
    std::cerr << "[FAIL] Windows did not activate the requested " << testCase.name
              << " profile. Query HRESULT=0x" << std::hex
              << static_cast<unsigned long>(activeProfileResult)
              << ", type=0x" << activeProfile.dwProfileType
              << ", LANGID=0x" << activeProfile.langid
              << ", CLSID.Data1=0x" << activeProfile.clsid.Data1
              << ", profile.Data1=0x" << activeProfile.guidProfile.Data1
              << ", expected profile.Data1=0x" << testCase.profileGuid->Data1
              << ", flags=0x" << activeProfile.dwFlags
              << ", substitute HKL=0x"
              << reinterpret_cast<ULONG_PTR>(activeProfile.hklSubstitute)
              << std::dec << '\n';
    DumpServiceDiagnostics();
    return false;
  }

  // Compare the manager created before the TSF thread context with the fresh
  // manager above. A cached manager can retain a stale active-profile view.
  if (profileManager) {
    TF_INPUTPROCESSORPROFILE cachedProfile{};
    const HRESULT cachedResult =
        profileManager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &cachedProfile);
    std::cerr << "[DIAG] Original TSF manager view: HRESULT=0x" << std::hex
              << static_cast<unsigned long>(cachedResult)
              << ", type=0x" << cachedProfile.dwProfileType
              << ", LANGID=0x" << cachedProfile.langid
              << ", profile.Data1=0x" << cachedProfile.guidProfile.Data1
              << ", flags=0x" << cachedProfile.dwFlags
              << std::dec << '\n';
  }

  // A TSF profile has two different identities here: its Bengali
  // input-language context (LANGID 0x0845) and its registered substitute
  // keyboard (built-in English US, 00000409). GetKeyboardLayout reports the
  // focused thread's active input locale and is therefore not required to be
  // numerically equal to the substitute HKL.
  const HKL activeThreadLayout = GetKeyboardLayout(0);
  ITfInputProcessorProfileSubstituteLayout* substituteLayoutManager = nullptr;
  const HRESULT substituteManagerResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileSubstituteLayout,
      reinterpret_cast<void**>(&substituteLayoutManager));
  HKL registeredSubstitute = nullptr;
  const HRESULT substituteResult =
      (SUCCEEDED(substituteManagerResult) && substituteLayoutManager)
          ? substituteLayoutManager->GetSubstituteKeyboardLayout(
                suborno::tsf::SubornoTSFCLSID, TEXTSERVICE_LANGID,
                *testCase.profileGuid, &registeredSubstitute)
          : substituteManagerResult;
  if (substituteLayoutManager) substituteLayoutManager->Release();

  std::cerr << "[DIAG] " << testCase.name
            << ": profile LANGID=0x" << std::hex << activeProfile.langid
            << ", registered substitute HKL=0x"
            << reinterpret_cast<ULONG_PTR>(registeredSubstitute)
            << ", editor thread input-locale HKL=0x"
            << reinterpret_cast<ULONG_PTR>(activeThreadLayout)
            << ", substitute HRESULT=0x"
            << static_cast<unsigned long>(substituteResult)
            << std::dec << '\n';

  if (FAILED(substituteResult) || registeredSubstitute != keyboardLayout) {
    std::cerr << "[FAIL] " << testCase.name
              << " did not expose the registered English (US) substitute "
              << "through GetSubstituteKeyboardLayout; HRESULT=0x" << std::hex
              << static_cast<unsigned long>(substituteResult)
              << ", actual=0x"
              << reinterpret_cast<ULONG_PTR>(registeredSubstitute)
              << ", expected=0x" << reinterpret_cast<ULONG_PTR>(keyboardLayout)
              << std::dec << ".\n";
    DumpServiceDiagnostics();
    return false;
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


// A child smoke-test process must establish its own Bengali input-language
// context. A parent PowerShell process selecting 0x0845 does not guarantee that
// a newly-created process/thread inherits that TSF language context.
class BengaliSmokeLanguageContext final {
 public:
  BengaliSmokeLanguageContext() = default;
  BengaliSmokeLanguageContext(const BengaliSmokeLanguageContext&) = delete;
  BengaliSmokeLanguageContext& operator=(const BengaliSmokeLanguageContext&) = delete;
  ~BengaliSmokeLanguageContext() { Cleanup(); }

  HRESULT Prepare() noexcept {
    const int count = GetKeyboardLayoutList(0, nullptr);
    if (count <= 0) {
      const DWORD error = GetLastError();
      return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
    }

    std::vector<HKL> layouts(static_cast<size_t>(count));
    int fetched = GetKeyboardLayoutList(count, layouts.data());
    if (fetched <= 0) {
      const DWORD error = GetLastError();
      return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
    }
    layouts.resize(static_cast<size_t>(fetched));

    const auto findBangla = [&]() noexcept -> HKL {
      for (const HKL layout : layouts) {
        if (LOWORD(reinterpret_cast<ULONG_PTR>(layout)) == TEXTSERVICE_LANGID) {
          return layout;
        }
      }
      return nullptr;
    };

    HKL banglaLayout = findBangla();
    if (!banglaLayout) {
      // KLID 00000445 can resolve to Bangla India (LANGID 0x0445) on some
      // systems. Accept it only when the actual HKL language word is 0x0845.
      (void)LoadKeyboardLayoutW(L"00000445", KLF_NOTELLSHELL);
      const int refreshedCount = GetKeyboardLayoutList(0, nullptr);
      if (refreshedCount > 0) {
        layouts.resize(static_cast<size_t>(refreshedCount));
        fetched = GetKeyboardLayoutList(refreshedCount, layouts.data());
        if (fetched > 0) {
          layouts.resize(static_cast<size_t>(fetched));
          banglaLayout = findBangla();
        }
      }
    }
    if (!banglaLayout) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);

    previousKeyboard_ =
        ActivateKeyboardLayout(banglaLayout, KLF_SETFORPROCESS);
    if (!previousKeyboard_) {
      const DWORD error = GetLastError();
      return HRESULT_FROM_WIN32(error != ERROR_SUCCESS ? error : ERROR_NOT_SUPPORTED);
    }

    HRESULT hr = CoCreateInstance(
        CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfThreadMgr, reinterpret_cast<void**>(&threadManager_));
    if (FAILED(hr) || !threadManager_) return FAILED(hr) ? hr : E_UNEXPECTED;

    hr = threadManager_->Activate(&clientId_);
    if (FAILED(hr)) return hr;
    threadManagerActive_ = true;

    // Do not activate TF_PROFILETYPE_KEYBOARDLAYOUT here: that would select
    // the native Bangla physical keyboard and override Suborno's registered
    // English (US) substitute. ChangeCurrentLanguage selects only the
    // Bengali (Bangladesh) TSF language context; the TIP profile is activated
    // by RunLayoutTest below.
    ITfInputProcessorProfiles* languageProfiles = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles,
        reinterpret_cast<void**>(&languageProfiles));
    if (FAILED(hr) || !languageProfiles) {
      if (languageProfiles) languageProfiles->Release();
      return FAILED(hr) ? hr : E_UNEXPECTED;
    }

    hr = languageProfiles->ChangeCurrentLanguage(TEXTSERVICE_LANGID);
    LANGID currentLanguage = 0;
    if (SUCCEEDED(hr)) {
      const ULONGLONG deadline = GetTickCount64() + 3000ULL;
      do {
        hr = languageProfiles->GetCurrentLanguage(&currentLanguage);
        if (hr == S_OK && currentLanguage == TEXTSERVICE_LANGID) break;
        PumpMessages(50);
        if (FAILED(hr)) break;
      } while (GetTickCount64() < deadline);
      if (SUCCEEDED(hr) && currentLanguage != TEXTSERVICE_LANGID) {
        hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
      }
    }
    languageProfiles->Release();
    return hr;
  }

  void Cleanup() noexcept {
    if (threadManager_) {
      if (threadManagerActive_) (void)threadManager_->Deactivate();
      threadManager_->Release();
      threadManager_ = nullptr;
    }
    threadManagerActive_ = false;
    clientId_ = TF_CLIENTID_NULL;
    if (previousKeyboard_) {
      (void)ActivateKeyboardLayout(previousKeyboard_, KLF_SETFORPROCESS);
      previousKeyboard_ = nullptr;
    }
  }

 private:
  ITfThreadMgr* threadManager_ = nullptr;
  TfClientId clientId_ = TF_CLIENTID_NULL;
  HKL previousKeyboard_ = nullptr;
  bool threadManagerActive_ = false;
};

}  // namespace

int RunSmokeTest() {
  ConfigureServiceDiagnostics();

  int exitCode = 1;
  HMODULE richEditModule = LoadLibraryW(L"Msftedit.dll");
  if (!richEditModule) {
    std::cerr << "[FAIL] Could not load Msftedit.dll.\n";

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

    return 1;
  }

  HWND hostWindow = CreateWindowExW(
      0, kHostWindowClass, L"Suborno TSF Input Smoke Test",
      WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 760, 260,
      nullptr, nullptr, instance, nullptr);
  if (!hostWindow) {
    std::cerr << "[FAIL] Could not create the TSF test host window.\n";
    FreeLibrary(richEditModule);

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

    return 1;
  }

  constexpr DWORD tsfStyles =
      SES_USECTF | SES_CTFALLOWEMBED | SES_CTFALLOWPROOFING | SES_CTFALLOWSMARTTAG;
  SendMessageW(editControl, EM_SETEDITSTYLE, tsfStyles, tsfStyles);
  ShowWindow(hostWindow, SW_SHOW);
  UpdateWindow(hostWindow);

  // BornoTSF loads the built-in US keyboard as a substitute layout; it
  // does not activate en-US as the current input language. Keep that identity
  // separate from the Bengali (Bangladesh) TSF profile LANGID 0x0845.
  HKL keyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  if (!keyboardLayout) {
    std::cerr << "[FAIL] Built-in English (US) substitute keyboard layout is unavailable.\\n";
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);

    return 1;
  }

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (FAILED(hr) || !profileManager) {
    std::cerr << "[FAIL] Could not create ITfInputProcessorProfileMgr.\n";
    if (profileManager) profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);

    return 1;
  }

  ITfInputProcessorProfiles* languageProfiles = nullptr;
  hr = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&languageProfiles));
  if (FAILED(hr) || !languageProfiles) {
    std::cerr << "[FAIL] Could not query the current TSF input language. HRESULT=0x"
              << std::hex << static_cast<unsigned long>(hr) << "\\n";
    if (languageProfiles) languageProfiles->Release();
    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);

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
    languageProfiles->Release();
    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);

    return 1;
  }

  // Create the TSF thread manager and change the input language only after
  // the Rich Edit window has been shown and is the focused text store. Window
  // activation can inherit the foreground application's input language, so
  // doing this before CreateWindow/SetFocus can silently revert to en-US.
  BengaliSmokeLanguageContext languageContext;
  const HRESULT languageContextResult = languageContext.Prepare();
  if (languageContextResult != S_OK) {
    std::cerr << "[FAIL] Could not prepare Bengali (Bangladesh) input language "
              << "after Rich Edit focus; HRESULT=0x" << std::hex
              << static_cast<unsigned long>(languageContextResult)
              << "; thread HKL=0x" << reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0))
              << "\\n";
    languageProfiles->Release();
    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    return 1;
  }

  LANGID currentLanguage = 0;
  hr = languageProfiles->GetCurrentLanguage(&currentLanguage);
  if (hr != S_OK || currentLanguage != TEXTSERVICE_LANGID) {
    std::cerr << "[FAIL] Rich Edit current input language is not Bengali (Bangladesh) "
              << "after focus-bound context setup; HRESULT=0x" << std::hex
              << static_cast<unsigned long>(hr) << ", LANGID=0x"
              << currentLanguage << ", thread HKL=0x"
              << reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0)) << "\\n";
    languageProfiles->Release();
    profileManager->Release();
    DestroyWindow(hostWindow);
    FreeLibrary(richEditModule);
    return 1;
  }
  languageProfiles->Release();
  std::cout << "[PASS] Focused Rich Edit thread uses Bengali (Bangladesh) LANGID 0x0845; "
            << "built-in US is loaded only as the substitute keyboard.\\n";

  const std::array<LayoutTestCase, 5> testCases = {{
      {&suborno::tsf::GuidProfileSuborno, "Borno Phonetic", "ami ", L"আমি "},
      {&suborno::tsf::GuidProfileAvroPhonetic, "Avro Phonetic", "bangla ", L"বাংলা "},
      {&suborno::tsf::GuidProfileKhipro, "Khipro", "baxla ", L"বাংলা "},
      {&suborno::tsf::GuidProfileNational, "National (Jatiyo)", "hfQVf ", L"বাংলা "},
      {&suborno::tsf::GuidProfileProbhat, "Probhat", "baLla ", L"বাংলা "},
  }};

  bool passed = true;
  for (const auto& testCase : testCases) {
    if (!RunLayoutTest(hostWindow, editControl, keyboardLayout, profileManager, testCase)) {
      passed = false;
      break;
    }
  }

  profileManager->Release();
  DestroyWindow(hostWindow);
  FreeLibrary(richEditModule);

  if (passed) {
    std::cout << "[PASS] All five BornoTSF-style Suborno TSF profiles typed in Rich Edit 4.1.\n";
    exitCode = 0;
  }
  return exitCode;
}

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

  const int exitCode = RunSmokeTest();
  CoUninitialize();
  return exitCode;
}
