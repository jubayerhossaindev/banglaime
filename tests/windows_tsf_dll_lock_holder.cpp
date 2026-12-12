// SPDX-License-Identifier: GPL-3.0-or-later
// CI-only helper that simulates a text application with SubornoTSF.dll loaded.
// It exits gracefully when Windows Restart Manager sends a shutdown request.

#include <windows.h>

namespace {

LRESULT CALLBACK LockHolderWindowProc(HWND window, UINT message,
                                      WPARAM wParam, LPARAM lParam) {
  switch (message) {
    case WM_QUERYENDSESSION:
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

int wmain(int argc, wchar_t* argv[]) {
  if (argc != 2 || argv[1] == nullptr) {
    return ERROR_INVALID_PARAMETER;
  }

  HMODULE tsfModule = LoadLibraryW(argv[1]);
  if (tsfModule == nullptr) {
    return static_cast<int>(GetLastError());
  }

  constexpr wchar_t kWindowClassName[] = L"SubornoTsfDllLockHolderWindow";
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = LockHolderWindowProc;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.lpszClassName = kWindowClassName;

  if (RegisterClassW(&windowClass) == 0) {
    const DWORD error = GetLastError();
    FreeLibrary(tsfModule);
    return static_cast<int>(error);
  }

  HWND window = CreateWindowExW(
      0, kWindowClassName, L"Suborno TSF DLL Lock Holder",
      WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 320, 180,
      nullptr, nullptr, windowClass.hInstance, nullptr);
  if (window == nullptr) {
    const DWORD error = GetLastError();
    UnregisterClassW(kWindowClassName, windowClass.hInstance);
    FreeLibrary(tsfModule);
    return static_cast<int>(error);
  }

  // Do not show the window. It exists only so Restart Manager can ask this
  // process to close without force-terminating it.
  OutputDebugStringW(L"Suborno TSF lock holder ready.\n");

  MSG message{};
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }

  UnregisterClassW(kWindowClassName, windowClass.hInstance);
  FreeLibrary(tsfModule);
  return ERROR_SUCCESS;
}
