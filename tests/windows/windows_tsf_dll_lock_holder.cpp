// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// CI-only GUI helper that simulates a text application with SubornoIME.dll loaded.
// Restart Manager must see a real top-level window so it can request graceful
// WM_QUERYENDSESSION / WM_ENDSESSION shutdown rather than classify this process
// as an unknown or console application.

// Shell API declarations depend on the Windows SDK base declarations.
// Keep the Windows SDK header order stable across clang-format runs.
// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on

namespace {

bool g_refuseShutdown = false;

LRESULT CALLBACK LockHolderWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
  case WM_QUERYENDSESSION:
    // The refusing mode verifies that silent setup never force-closes an app.
    return g_refuseShutdown ? FALSE : TRUE;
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

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv == nullptr) {
    return static_cast<int>(GetLastError());
  }
  if ((argc != 2 && argc != 3) || argv[1] == nullptr || argv[1][0] == L'\0' ||
      (argc == 3 && lstrcmpiW(argv[2], L"--refuse-shutdown") != 0)) {
    LocalFree(argv);
    return ERROR_INVALID_PARAMETER;
  }
  g_refuseShutdown = argc == 3;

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

  HWND window =
      CreateWindowExW(0, kWindowClassName, L"Suborno TSF DLL Lock Holder", WS_OVERLAPPEDWINDOW,
                      CW_USEDEFAULT, CW_USEDEFAULT, 320, 180, nullptr, nullptr, instance, nullptr);
  if (window == nullptr) {
    const DWORD error = GetLastError();
    UnregisterClassW(kWindowClassName, instance);
    FreeLibrary(tsfModule);
    return static_cast<int>(error);
  }

  // A visible main window allows Restart Manager to issue regular GUI shutdown
  // messages. No application-restart registration is added.
  ShowWindow(window, showCommand == SW_HIDE ? SW_SHOWNOACTIVATE : showCommand);
  UpdateWindow(window);
  OutputDebugStringW(L"Suborno TSF GUI lock holder ready.\n");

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
