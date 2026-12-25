# SPDX-FileCopyrightText: 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Contract: the custom native installer draws the six reference
# screens with Direct2D/DirectWrite and drives the Inno engine
# silently with /NORESTART, so the proven upgrade safety
# (rename-then-delete, no application closing, no block, no restart)
# is preserved. Regression guard for the 2026-12-25 PC video: the
# stock Inno wizard could not match the reference design.
#
# Source contract, not runtime proof: the CI screenshot probe
# (scripts/windows/installer_visual_probe.ps1) plus a real-PC install
# are the runtime evidence.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/installer/main.cpp" installer_text)
file(READ "${SOURCE_ROOT}/installer/windows/suborno_installer.iss" iss_text)

set(contract_failures "")

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    set(contract_failures
        "${contract_failures}\n  - ${label} (missing: ${needle})"
        PARENT_SCOPE)
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    set(contract_failures
        "${contract_failures}\n  - ${label} (forbidden: ${needle})"
        PARENT_SCOPE)
  endif()
endfunction()

# Six reference screens, drawn natively.
foreach(screen Welcome Features Installing Update Done Uninstall)
  require_contains("${installer_text}" "Screen::${screen}"
                   "reference screen ${screen}")
endforeach()
require_contains("${installer_text}" "D2D1CreateFactory" "Direct2D rendering")
require_contains("${installer_text}" "DWriteCreateFactory"
                 "DirectWrite Bengali shaping")
require_contains("${installer_text}" "Nirmala UI"
                 "Bengali shaping font (Welcome heading garble fix)")
require_contains("${installer_text}" "--screenshot="
                 "visual-regression screenshot mode")

# Reference copy, actual version (never the mockup's 2.0).
require_contains("${installer_text}" "শুরু করুন" "welcome primary button")
require_contains("${installer_text}" "সহজ টাইপিং" "feature card 1")
require_contains("${installer_text}" "স্মার্ট সাজেশন" "feature card 2")
require_contains("${installer_text}" "সব অ্যাপে চলে" "feature card 3")
require_contains("${installer_text}" "পুনরায় চালু করার প্রয়োজন নেই"
                 "update no-restart copy")
require_contains("${installer_text}" "বাংলা লেখা শুরু করুন" "done primary button")
require_contains("${installer_text}" "আমার সেটিংস ও ব্যক্তিগত শব্দভাণ্ডার মুছে ফেলুন"
                 "uninstall delete-data checkbox")
require_absent("${installer_text}" "২.০" "mockup version must not ship")
require_absent("${installer_text}" "Ctrl+Alt+B" "shortcut not shown to users")

# Engine safety: silent Inno, never restart, calm failure.
require_contains("${installer_text}" "/VERYSILENT" "silent engine")
require_contains("${installer_text}" "/NORESTART" "no forced restart")
require_contains("${installer_text}" "/DELETEALLDATA=1"
                 "uninstall delete-all only on checkbox")
require_contains("${iss_text}" "AlwaysRestart=no" "Inno never restarts")
require_contains("${iss_text}" "RenameInstalledBinariesForUpgrade"
                 "rename-then-delete upgrade")

if(contract_failures)
  message(FATAL_ERROR "native installer contract failed:${contract_failures}")
endif()
message(STATUS "native installer contract: PASS")
