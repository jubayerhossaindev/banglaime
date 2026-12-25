# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the OSK reference audit (2026-12-25):
# the reference concept (Light/Dark/Green) has no title bar and
# shows an icon before every special-key label, while the shipped
# OSK painted a "Suborno On-Screen Keyboard" title row, text-only
# special keys, hid the red Bangla corner legend in English mode,
# and clamped the size buttons to 85-130%; a later audit found the
# 75% floor still overflowed small monitors, so the range is 40-150%.
#
# This is a source contract, not runtime proof: it cannot see
# pixels. The real proof is the CI native-surface audit screenshot
# (osk-default.png / osk-bangla-mode.png) plus the 47 printable
# key Bengali readback in audit_native_surfaces.ps1, whose click
# geometry must stay in sync with RebuildLayout.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/desktop/OskWindow.cpp" osk_text)
file(READ "${SOURCE_ROOT}/tests/e2e/scripts/audit_native_surfaces.ps1" audit_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" settings_text)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "OSK reference contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "OSK reference contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# No painted title bar: the window title string stays for window
# enumeration/accessibility, but no title text is drawn and no
# title row is reserved in the layout.
require_absent("${osk_text}" "titleRc" "painted OSK title bar is back")
require_absent("${osk_text}" "titleH" "OSK title row height is back")

# Special keys carry a drawn icon (Backspace/Tab/Caps/Shift/Enter),
# not text alone.
require_contains("${osk_text}" "DrawSpecialKeyIcon"
                 "special-key icons must be drawn")

# Size range is 40-150%: the minus floor must match the FittedRect
# auto-fit floor (40%), or a small monitor cannot shrink the OSK
# enough by hand even though auto-fit already renders at 40%.
require_contains("${osk_text}" "std::max(40, desiredScalePercent_"
                 "OSK minimum size must be 40%")
require_contains("${osk_text}" "std::min(150, desiredScalePercent_"
                 "OSK maximum size must be 150%")

# The red Bangla corner legend is a preview of what the key types
# in Bangla mode; it must not vanish in English mode.
require_absent("${osk_text}" "settings_.imeEnabled && kd.lowerChar"
               "corner legend must not be gated on Bangla mode")
require_contains("${osk_text}" "ComputeBanglaLegend"
                 "corner legend needs a mode-independent Bangla preview")

# Scope guard: no Esc/F-row/Alt/Win/numpad keys were added.
require_absent("${osk_text}" "VK_F1" "F-row keys are out of OSK scope")
require_absent("${osk_text}" "VK_MENU" "Alt key is out of OSK scope")
require_absent("${osk_text}" "VK_LWIN" "Win key is out of OSK scope")
require_absent("${osk_text}" "VK_NUMPAD" "numpad keys are out of OSK scope")

# The E2E audit click geometry mirrors RebuildLayout (unit 48,
# row height 40, pill row at the top). If the layout moves, the
# audit must move with it or the 47-key readback clicks air.
require_contains("${audit_text}" "Convert-DipToPixel 48 $dpi"
                 "audit OSK key unit must match RebuildLayout")
require_contains("${audit_text}" "Convert-DipToPixel 40 $dpi"
                 "audit OSK row height must match RebuildLayout")

# Green is ThemeId 10; the registry loader must accept it or the
# Green OSK can never render after a restart (only Dark/Light did).
# The bound is the enum-derived kMaxStoredThemeValue (= Green), not a
# hard-coded 10 that a future theme would silently outgrow.
require_contains("${settings_text}" "dw <= kMaxStoredThemeValue"
                 "Theme loader must accept Green (10)")

# Screenshot proof must exist for both mode highlights and all
# three themes, not only Dark Bangla mode.
require_contains("${audit_text}" "OSK-MODE-HIGHLIGHT"
                 "audit must prove pill highlight in both modes")
require_contains("${audit_text}" "osk-theme-"
                 "audit must capture Light/Green/Dark OSK screenshots")
