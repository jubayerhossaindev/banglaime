# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for virtual-button press capture (slice AH, and
# Settings in slice AN).
#
# Layout/Sync/OSK/About/Welcome/Settings activate on button-down and
# ThemedMenu selects on button-up; that timing is a user UX decision
# and must not change here. What was broken: only title-bar drags took mouse
# capture, so a press released outside the window (or a press whose
# activation hid the window, or capture stolen by Alt+Tab/another
# window) never delivered WM_LBUTTONUP/WM_MOUSELEAVE to the window and
# pressed/hover stayed painted. Welcome did not even arm
# TrackMouseEvent leave tracking.
#
# Contract per window:
#   1. Button-down on a virtual button takes SetCapture before
#      activating; SetCapture neither activates a NOACTIVATE window
#      nor moves keyboard focus.
#   2. Button-up snapshots and clears pressed/drag state before
#      ReleaseCapture (which synchronously re-enters
#      WM_CAPTURECHANGED), and only releases capture it still owns.
#   3. WM_CAPTURECHANGED to another window and WM_CANCELMODE clear
#      pressed and hover; the window's own ReleaseCapture (lParam
#      null, mouse still over the button) must not clear hover.
#   4. Activation that hides the window releases capture and clears
#      pressed/hover before ShowWindow(SW_HIDE).
#   5. Show() resets pressed/hover so a reopen never paints stale
#      state (SyncType previously reset pressed but not hover).
#   6. ThemedMenu resolves a captured button-up against the deepest
#      level under the cursor in screen coordinates, so press-drag
#      from a parent row into a submenu still selects there, and
#      releases capture before opening a submenu/dismissing.
#
# Source contract, not runtime proof: real press-drag-release-outside,
# Alt+Tab mid-press and submenu drag-select on Windows CI/PC are the
# proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "press capture contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_order text first second label)
  string(FIND "${text}" "${first}" first_at)
  string(FIND "${text}" "${second}" second_at)
  if(first_at EQUAL -1
     OR second_at EQUAL -1
     OR NOT first_at LESS second_at)
    message(FATAL_ERROR "press capture contract broken: ${label} (${first} must precede ${second})")
  endif()
endfunction()

# Windows with pressed state: capture before activate, snapshot-clear
# before release, hover cleared on stolen capture / cancel mode.
foreach(window LayoutEditorWindow SyncTypeWindow OskWindow)
  file(READ "${SOURCE_ROOT}/apps/desktop/${window}.cpp" text)
  require_contains("${text}" "SetCapture(hwnd);\n      self->Activate"
                   "${window} must capture before activating on button-down")
  require_contains("${text}" "Snapshot and clear before ReleaseCapture"
                   "${window} button-up must snapshot before releasing capture")
  require_contains("${text}" "if (GetCapture() == hwnd) {\n      ReleaseCapture();"
                   "${window} must only release capture it still owns")
  require_contains("${text}" "const bool hoverStale = lParam != 0"
                   "${window} stolen capture must clear hover, own release must not")
  require_contains("${text}" "case WM_CANCELMODE:" "${window} must handle WM_CANCELMODE")
endforeach()

# Hide-on-activate releases capture before hiding.
file(READ "${SOURCE_ROOT}/apps/desktop/LayoutEditorWindow.cpp" layout_text)
require_order(
  "${layout_text}"
  "if (GetCapture() == hwnd_) {\n      ReleaseCapture();\n    }\n    ShowWindow(hwnd_, SW_HIDE);"
  "ShowWindow(hwnd_, SW_HIDE);\n    return;\n  }\n  if (id >= 10"
  "Layout close must release capture before hiding")

file(READ "${SOURCE_ROOT}/apps/desktop/SyncTypeWindow.cpp" sync_text)
require_contains("${sync_text}" "pressedId_ = 0;\n  hoverId_ = 0;\n  focusId_"
                 "SyncType Show must reset hover as well as pressed")
require_order("${sync_text}" "ReleaseCapture();\n    }\n    ShowWindow(hwnd_, SW_HIDE);"
              "} else if (id == 2" "SyncType close must release capture before hiding")

file(READ "${SOURCE_ROOT}/apps/desktop/OskWindow.cpp" osk_text)
require_contains(
  "${osk_text}"
  "pressedKeyBox_ = -1;\n  pressedButtonId_ = 0;\n  hoverButtonId_ = 0;\n  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);"
  "OSK Show must reset pressed/hover and stay NOACTIVATE")
require_order(
  "${osk_text}"
  "if (GetCapture() == hwnd_) {\n      ReleaseCapture();\n    }\n    ShowWindow(hwnd_, SW_HIDE);"
  "void OskWindow::Destroy()" "OSK Hide must release capture before hiding")
require_contains("${osk_text}" "WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE"
                 "OSK must keep its NOACTIVATE window style")

# Hover-only windows: capture on press, release on up, hover reset.
file(READ "${SOURCE_ROOT}/apps/desktop/AboutWindow.cpp" about_text)
require_contains("${about_text}" "SetCapture(hwnd);\n      self->Activate(hitId);"
                 "About must capture before activating on button-down")
require_contains("${about_text}" "hoverId_ = 0;\n  ShowWindow(hwnd_, SW_SHOWNORMAL);"
                 "About Show must reset hover")
require_order(
  "${about_text}" "hoverId_ = 0;\n    if (GetCapture() == hwnd_) {" "checkedUpdates_ = true;"
  "About close must clear hover/release capture before hiding")

file(READ "${SOURCE_ROOT}/apps/desktop/WelcomeWindow.cpp" welcome_text)
require_contains("${welcome_text}" "TrackMouseEvent(&tme);" "Welcome must arm mouse-leave tracking")
require_contains("${welcome_text}" "case WM_MOUSELEAVE:" "Welcome must clear hover on mouse-leave")
require_contains("${welcome_text}" "SetCapture(hwnd);\n      self->Activate(hitId);"
                 "Welcome must capture before activating on button-down")
require_contains("${welcome_text}" "case WM_LBUTTONUP:"
                 "Welcome must release press capture on button-up")
require_order("${welcome_text}" "hoverId_ = 0;\n    if (GetCapture() == hwnd_) {"
              "if (!finished_) {" "Welcome Finish must clear hover/release capture before hiding")

# ThemedMenu: capture on press, screen-coordinate level resolution on
# up, release before submenu-open/dismiss, hover clear on cancel.
file(READ "${SOURCE_ROOT}/apps/desktop/ThemedMenu.cpp" menu_text)
require_contains("${menu_text}" "case WM_LBUTTONDOWN:"
                 "ThemedMenu must take capture on button-down")
require_contains("${menu_text}" "MapWindowPoints(hwnd, nullptr, &ptScreen, 1);"
                 "ThemedMenu button-up must resolve the level under the cursor")
require_order(
  "${menu_text}" "if (GetCapture() == hwnd) {\n      ReleaseCapture();\n    }"
  "OpenSubmenuIfNeeded(target, hitIdx);" "ThemedMenu must release capture before opening a submenu")
require_contains("${menu_text}" "case WM_CANCELMODE:"
                 "ThemedMenu must clear hover on WM_CANCELMODE")
require_contains("${menu_text}" "lvl->depth == 0 ? 0UL : WS_EX_NOACTIVATE"
                 "ThemedMenu submenus must keep NOACTIVATE semantics")

# Settings (slice AN): zone presses took no capture (only title-bar
# and slider drags did), so Alt+Tab/a system dialog/focus loss during
# a press delivered no button-up, capture-change or mouse-leave and
# pressed/hover stayed painted; Save/Close hid without clearing
# hover and Show reset pressed but not hover, so a reopen could paint
# the previous session's hover. Same pattern as above, plus
# deactivation clears the look for hover-only focus loss (Settings is
# a normal activatable window, unlike the NOACTIVATE surfaces), and
# the modal dropdown releases capture before its loop. Draft
# semantics are not part of this contract and must not change here:
# Save still applies then hides, Close/Cancel/Escape still discard.
file(READ "${SOURCE_ROOT}/apps/desktop/SettingsWindow.cpp" settings_text)
require_order(
  "${settings_text}" "SetCapture(hwnd_);\n    SetFocus(hwnd_);" "ActivateZone(hitId, hitRc);"
  "Settings must capture on zone button-down before activating")
require_contains("${settings_text}" "Snapshot and clear before ReleaseCapture"
                 "Settings button-up must snapshot before releasing capture")
require_contains("${settings_text}" "if (GetCapture() == hwnd_) {\n    ReleaseCapture();"
                 "Settings must only release capture it still owns")
require_contains("${settings_text}" "const bool hoverStale = lParam != 0;"
                 "Settings stolen capture must clear hover, own release must not")
require_contains("${settings_text}" "case WM_CANCELMODE:\n    self->CancelDragState();"
                 "Settings must clear pressed/hover on WM_CANCELMODE")
require_contains("${settings_text}" "LOWORD(wParam) == WA_INACTIVE"
                 "Settings deactivation must clear pressed/hover on focus loss")
require_order(
  "${settings_text}" "CancelDragState();\n  if (hwnd_ && GetCapture() == hwnd_) {"
  "ShowWindow(hwnd_, SW_HIDE);" "Settings hide must clear state and release capture before hiding")
require_order(
  "${settings_text}"
  "CancelDragState();\n  if (GetCapture() == hwnd_) {\n    ReleaseCapture();\n  }\n  InvalidateRect(hwnd_, nullptr, FALSE);\n  const UINT picked = ThemedMenu::Track"
  "openDropdownId_ = 0;"
  "Settings dropdown must release capture before the modal menu loop")
require_contains("${settings_text}" "pressedZoneId_ = 0;\n  hoverZoneId_ = 0;"
                 "Settings Show must reset hover as well as pressed")
require_contains("${settings_text}" "draftDirty_ = false;\n    HideWindow();"
                 "Settings Save must still apply-then-hide through the capture-safe hide")
require_contains(
  "${settings_text}"
  "void SettingsWindow::HideDiscardingDraft() {\n  draftDirty_ = false;\n  HideWindow();"
  "Settings discard must still clear the draft flag then hide")

message(STATUS "press capture contract holds")
