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
file(READ "${SOURCE_ROOT}/scripts/windows/test_desktop_app_typing.ps1" desktop_e2e_text)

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
require_contains("${topbar_text}" "UpdateWindow(hwnd_)" "PaintNow must force the synchronous paint")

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

# --- Top Bar + menu UI polish (2026-12-25, reference pill audit) ---
file(READ "${SOURCE_ROOT}/apps/desktop/ThemedMenu.cpp" menu_text)

# 6. The layout/tools/close menu had the same white-flash root cause
#    as (1): WM_ERASEBKGND returned 1 without painting and the class
#    has no brush, so the popup surface stayed default white until
#    WM_PAINT. Erase must fill the theme card surface.
require_contains("${menu_text}" "SetDCBrushColor(eraseDc, st.pal.cardBg)"
                 "menu WM_ERASEBKGND must paint the theme cardBg, not return 1 blank")

# 7. Menu rows need a pressed state (surfaceActive), not only hover:
#    a click that only changes on button-up reads as unresponsive.
require_contains("${menu_text}" "pressedIdx"
                 "menu must track and paint a pressed row")
require_contains("${menu_text}" "pal.surfaceActive"
                 "menu pressed row must use the surfaceActive token")

# 8. The close (X) menu must anchor to the close zone, right-aligned
#    to the bar edge -- it previously anchored to zoneRects_[0] (the
#    logo), so the exit menu opened under the wrong end of the bar.
require_contains("${topbar_text}" "RECT r = zoneRects_[3];"
                 "close menu must anchor to the close zone")

# 9. RoundRect takes ellipse width/height, so the focus-ring radius
#    must be doubled like FillRoundRect does; undoubled it drew a
#    ring half as round as the hover fill it outlines.
require_contains("${topbar_text}" "ringRadius * 2, ringRadius * 2"
                 "Top Bar focus ring radius must be doubled for RoundRect")

# 10. Zone insets are logical pixels and must DPI-scale, or the
#     hover/focus spacing collapses at 150-200% scaling.
require_contains("${topbar_text}" "const int inset = draw::DpiScale(2, dpi_);"
                 "Top Bar zone inset must DPI-scale")

# 11. Menu tick / chevron / close-cross strokes were fixed 1-2 px, so
#     at 200% DPI they rendered hair-thin inside doubled rects.
require_contains("${themedraw_text}" "CreatePen(PS_SOLID, std::max(2, s / 9), col)"
                 "menu checkmark stroke must scale with its rect")

# 12. Screenshot audit 2026-12-25: layout menu must match the
#     reference -- brand header, keyboard icon per layout, English
#     row, selected tick at the right edge, and no Encoding row.
require_contains("${topbar_text}" "ThemedMenuItem::Header(L\"Suborno\")"
                 "layout menu must start with the Suborno brand header")
require_contains("${topbar_text}" "ThemedMenuIcon::Keyboard"
                 "layout rows must carry the keyboard icon")
require_contains("${topbar_text}" "CMD_ENGLISH, L\"English\""
                 "layout menu must have an English row")
require_absent("${topbar_text}" "L\"Encoding\""
               "Encoding row is back in the Top Bar layout menu")
require_contains("${menu_text}" "draw::DrawCheckmark(hdc, tRc, pal.accent)"
                 "selected-row tick must draw at the right edge (tRc)")

# 13. The desktop typing E2E clicks layout rows by DIP offset; with
#     the brand header at row 0, Avro's center is 49 (padY 4 + header
#     30 + half row 15), not 19. Clicking 19 hits the non-selectable
#     header and the menu stays open (CI run 51789764194).
require_contains("${desktop_e2e_text}" "$rowOffset = 49 + (30 * $rowIndex)"
                 "desktop E2E layout click must skip the menu header row")

# 14. National/Probhat are submenu parents: the selected Normal/
#     Traditional child is hidden until the submenu opens, so the
#     parent row itself must carry the tick. Submenu() had no
#     checked/radio parameter at all, so no call site could ever
#     tick a parent (PC screenshot audit 2026-12-25). The factory
#     derives the parent tick from any checked/radio descendant,
#     which also ticks tray "Keyboard Layout" and "Quick Theme".
file(READ "${SOURCE_ROOT}/apps/desktop/ThemedMenu.h" menu_header_text)
require_contains("${menu_header_text}" "it.checked = HasCheckedDescendant(sub);"
                 "submenu parent must derive its tick from a checked descendant")

# 15. Tray double tick: the tray layout radios were not gated on
#     Bangla mode, so in English mode the saved layout AND the
#     English row both showed a tick. The Top Bar menu already
#     gates with banglaOn; the tray must match.
require_contains("${main_text}" "banglaOn && settings_.currentLayout =="
                 "tray Avro radio must be gated on Bangla mode")
require_contains("${main_text}" "banglaOn && isNat && !isTrad"
                 "tray National Normal radio must be gated on Bangla mode")
require_contains("${main_text}" "banglaOn && isProb && isTrad"
                 "tray Probhat Traditional radio must be gated on Bangla mode")
