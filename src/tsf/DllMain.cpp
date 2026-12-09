// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Private.h"
#include "Globals.h"

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID /*pvReserved*/) {
  switch (dwReason) {
    case DLL_PROCESS_ATTACH:
      DisableThreadLibraryCalls(hInstance);
      suborno::tsf::g_dllInstance = hInstance;
      suborno::tsf::g_wmSettingsChanged = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
      if (!InitializeCriticalSectionAndSpinCount(&suborno::tsf::g_cs, 0)) {
        return FALSE;
      }
      break;
    case DLL_PROCESS_DETACH:
      DeleteCriticalSection(&suborno::tsf::g_cs);
      break;
    default:
      break;
  }
  return TRUE;
}
