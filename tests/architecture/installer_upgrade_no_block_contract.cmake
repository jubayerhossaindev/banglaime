# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract (PC screenshot 2026-12-25): upgrading over an
# existing install showed "Suborno is still being used by one or more
# applications. Save your work and close those applications, then
# retry." with a red X and "Setup cannot continue", even though the
# host was not running -- the TSF DLL stays mapped in Explorer and
# other text apps. That message scares users into uninstalling.
#
# Contract: an upgrade must never block on, or ask the user to close,
# applications that merely have the old TSF DLL mapped. The old
# DLL/host/cleanup binaries are renamed aside to unique
# *.delete-<random> names (a mapped image can be renamed on the same
# volume), the new files are installed under the original names, and
# only the unique renamed names may be queued for restart deletion.
# Only Suborno's own tray host is asked to quit. Settings and learned
# words are preserved (no delete-all on upgrade).
#
# Source contract, not runtime proof: the locked-DLL upgrade E2E leg
# (scripts/windows/test_installer_upgrade_locked_dll.ps1 in CI) and a
# real-PC upgrade are the runtime evidence.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/installer/windows/suborno_installer.iss" installer_text)
file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)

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
        "${contract_failures}\n  - ${label} (found: ${needle})"
        PARENT_SCOPE)
  endif()
endfunction()

# The scary block message must never come back, in any wording that
# tells the user to close their applications to upgrade.
require_absent("${installer_text}" "still being used by one or more applications"
               "upgrade must not block with the still-being-used message")
require_absent("${installer_text}" "close those applications, then retry"
               "upgrade must not tell the user to close applications")
require_absent("${installer_text}" "Close text applications and retry"
               "upgrade must not tell the user to close text applications")

# Upgrade preparation renames the old binaries aside instead of
# closing user applications or deleting the mapped DLL in place.
require_contains("${installer_text}" "--rename-for-upgrade"
                 "upgrade must rename old binaries aside via the helper")
require_contains("${cleanup_text}" "--rename-for-upgrade"
                 "helper must implement the upgrade rename mode")
require_absent("${installer_text}" "CloseSubornoTsfUsers"
               "upgrade preparation must not close TSF user applications")
# The helper keeps Restart Manager modes for CI diagnostics only; the
# installer itself must never invoke them, under any function name.
require_absent("${installer_text}" "--graceful-only"
               "installer must never invoke the Restart Manager close path")
require_absent("${installer_text}" "' --silent'"
               "installer must never invoke the Restart Manager silent path")

# Only Suborno's own host is asked to quit, best-effort.
require_contains("${installer_text}" "RequestInstalledHostQuitForUpgrade"
                 "upgrade asks only its own tray host to quit")

# Calm wording if anything still fails: settings are safe.
require_contains("${installer_text}" "Your settings and learned words are safe"
                 "failure wording must reassure that settings are safe")

# Settings preservation: upgrade never runs delete-all user data.
string(FIND "${installer_text}" "function PrepareToInstall(" prepare_at)
string(FIND "${installer_text}" "function RemoveCurrentUserAutoStartEntry(" prepare_end_at)
if(prepare_at EQUAL -1 OR prepare_end_at EQUAL -1 OR NOT prepare_at LESS prepare_end_at)
  set(contract_failures
      "${contract_failures}\n  - PrepareToInstall body not found")
else()
  math(EXPR prepare_len "${prepare_end_at} - ${prepare_at}")
  string(SUBSTRING "${installer_text}" ${prepare_at} ${prepare_len} prepare_text)
  require_absent("${prepare_text}" "delete-user-data"
                 "upgrade must never delete user data")
endif()

# No restart demand, ever: Inno's pending-file check must find no
# Suborno entries (stale ones from older versions are cleared in
# InitializeSetup, before that check), and Setup never asks to restart.
require_contains("${installer_text}" "AlwaysRestart=no"
                 "Setup must never demand a restart")
require_contains("${installer_text}" "ClearStalePendingOperationsForSuborno"
                 "stale pending entries from older versions must be cleared")
require_absent("${installer_text}" "NeedsRestart := True"
               "PrepareToInstall must never demand a restart")
require_absent("${installer_text}" "need to restart your computer"
               "no restart-demand wording may reach the user")

# Installer UI follows the Suborno theme within Inno Setup limits:
# red-green welcome banner, small logo image, calm welcome text.
require_contains("${installer_text}" "WizardImageFile=assets\\wizard-large.bmp"
                 "welcome banner image must be wired")
require_contains("${installer_text}" "WizardSmallImageFile=assets\\wizard-small.bmp"
                 "small logo image must be wired")
require_contains("${installer_text}" "amar  →  আমার"
                 "finished page must show the amar to Bangla example")
require_contains("${installer_text}" "কেন সুবর্ণ বেছে নেবেন"
                 "features screen must exist")
require_contains("${installer_text}" "পুনরায় চালু করার প্রয়োজন নেই"
                 "update screen must say no restart is needed")
require_contains("${installer_text}" "WelcomeLabel1="
                 "calm themed welcome text must be set")
foreach(asset wizard-large.bmp wizard-small.bmp)
  if(NOT EXISTS "${SOURCE_ROOT}/installer/windows/assets/${asset}")
    set(contract_failures
        "${contract_failures}\n  - wizard asset missing: installer/windows/assets/${asset}")
  endif()
endforeach()

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Installer upgrade no-block contract broken:${contract_failures}")
endif()
message(STATUS "Installer upgrade no-block contract: PASS")
