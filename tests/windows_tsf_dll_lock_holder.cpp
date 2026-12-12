// SPDX-License-Identifier: GPL-3.0-or-later
// CI-only GUI helper that simulates a text application with SubornoTSF.dll loaded.
// Restart Manager must see a real top-level window so it can request graceful
// WM_QUERYENDSESSION / WM_ENDSESSION shutdown rather than classify this process
// as an unknown or console application.

#include <windows.h>
#include <shellapi.h>

namespace {

LRESULT CALLBACK LockHolderWindowProc(HWND window, UINT message,
                                      WPARAM wParam, LPARAM lParam) {
  switch (message) {
    case WM_QUERYENDSESSION:
      // No user document is open in this test process, so shutdown is safe.
      return TRUE;
    case WM_ENDSESSION:
      if (wParam != FALSE) {
        DestroyWindow(window);
      }
      return 0;
    case WM_CLOSE:
      DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    default:
      return DefWindowProcW(window, message, wParam, lParam);
  }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv == nullptr) {
    return static_cast<int>(GetLastError());
  }
  if (argc != 2 || argv[1] == nullptr || argv[1][0] == L'\\0') {
    LocalFree(argv);
    return ERROR_INVALID_PARAMETER;
  }

  HMODULE tsfModule = LoadLibraryW(argv[1]);
  LocalFree(argv);
  if (tsfModule == nullptr) {
    return static_cast<int>(GetLastError());
  }

  constexpr wchar_t kWindowClassName[] = L"SubornoTsfDllLockHolderWindow";
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = LockHolderWindowProc;
  windowClass.hInstance = instance;
  windowClass.lpszClassName = kWindowClassName;

  if (RegisterClassW(&windowClass) == 0) {
    const DWORD error = GetLastError();
    FreeLibrary(tsfModule);
    return static_cast<int>(error);
  }

  HWND window = CreateWindowExW(
      0, kWindowClassName, L"Suborno TSF DLL Lock Holder",
      WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 320, 180,
      nullptr, nullptr, instance, nullptr);
  if (window == nullptr) {
    const DWORD error = GetLastError();
    UnregisterClassW(kWindowClassName, instance);
    FreeLibrary(tsfModule);
    return static_cast<int>(error);
  }

  // Restart Manager classifies this as a normal GUI app with a main window and
  // sends its regular shutdown messages. Do not register for application restart:
  // the lock-holder must stay closed after the installer releases the DLL.
  ShowWindow(window, showCommand == SW_HIDE ? SW_SHOWNOACTIVATE : showCommand);
  UpdateWindow(window);
  OutputDebugStringW(L"Suborno TSF GUI lock holder ready.\\n");

  MSG message{};
  int messageResult = 0;
  while ((messageResult = GetMessageW(&message, nullptr, 0, 0)) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }

  UnregisterClassW(kWindowClassName, instance);
  FreeLibrary(tsfModule);
  return messageResult == -1 ? static_cast<int>(GetLastError()) : ERROR_SUCCESS;
}
