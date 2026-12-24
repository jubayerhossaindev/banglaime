# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the white Top Bar bug (real-PC video,
# 2026-12-24: blank white bar for ~2 s on double-click open).
#
# Root causes pinned here:
#   1. WM_ERASEBKGND returned 1 without painting, so the surface stayed
#      default white until the low-priority WM_PAINT ran.
#   2. A hardcoded dark class brush (leaked, never deleted) would
#      black-flash light themes and was never used by DefWindowProc
#      because of (1).
#   3. RegisterClassExW result was unchecked.
#   4. Create() called UpdateWindow without an explicit invalidation;
#      UpdateWindow only paints synchronously with a non-empty update
#      region.
#   5. Double-click/tray open ran PersistAndSync (registry save +
#      broadcast) before showing/painting the bar.
#
# This is a source contract, not runtime proof: it cannot see pixels.
# The real proof is the PC double-click test (cold process and
# existing host) recorded in the IME skill checklist.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/desktop/TopbarWindow.cpp" topbar_text)
file(READ "${SOURCE_ROOT}/apps/desktop/ThemeDraw.cpp" themedraw_text)
file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "Top Bar paint contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "Top Bar paint contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1+2: no allocated/hardcoded class brush; erase paints the theme.
require_absent("${topbar_text}" "CreateSolidBrush(RGB(24, 24, 28))"
               "hardcoded dark class brush is back")
require_contains("${topbar_text}" "wc.hbrBackground = nullptr"
                 "class brush must stay null so WM_ERASEBKGND owns the background")
require_contains("${topbar_text}" "SetDCBrushColor(hdc, pal.windowBg)"
                 "WM_ERASEBKGND/paint must fill the selected theme windowBg")

# 3: registration result checked, already-exists tolerated.
require_contains("${topbar_text}" "RegisterClassExW(&wc) == 0"
                 "RegisterClassExW result must be checked")
require_contains("${topbar_text}" "ERROR_CLASS_ALREADY_EXISTS"
                 "re-creating the Top Bar must tolerate an existing class")

# 4: synchronous paint = explicit erase-invalidation + UpdateWindow.
require_contains("${topbar_text}" "InvalidateRect(hwnd_, nullptr, TRUE)"
                 "PaintNow must explicitly invalidate with erase")
require_contains("${topbar_text}" "UpdateWindow(hwnd_)"
                 "PaintNow must force the synchronous paint")

# Buffered paint allocation failure falls back to direct painting,
# never to blitting undefined pixels.
require_contains("${themedraw_text}" "memDc_ = targetDc"
                 "BufferedPaint must fall back to direct painting on GDI failure")

# 5: paint before persist on both double-click paths and tray click.
require_contains("${main_text}" "ShowTopbarNow();\n      if (!PersistAndSync())"
                 "cold double-click must paint before PersistAndSync")
require_contains("${main_text}" "self->ShowTopbarNow();\n        self->PersistAndSync();"
                 "existing-host double-click/tray must paint before PersistAndSync")

message(STATUS "Top Bar paint contract holds")
