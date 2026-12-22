// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Globals.h"
#include "Private.h"

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID /*pvReserved*/) {
  if (dwReason == DLL_PROCESS_ATTACH) {
    // No per-thread notifications are needed, and the shared critical
    // section must exist before any TSF object can be created.
    DisableThreadLibraryCalls(hInstance);
    suborno::tsf::g_dllInstance = hInstance;
    if (InitializeCriticalSectionAndSpinCount(&suborno::tsf::g_cs, 0) == FALSE) {
      return FALSE;
    }
  } else if (dwReason == DLL_PROCESS_DETACH) {
    DeleteCriticalSection(&suborno::tsf::g_cs);
  }
  return TRUE;
}
