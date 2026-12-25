# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the indicator CI proof leg (Slice AL):
#   1. The installer E2E job seeds a visible pre-install indicator
#      state (ShowStatus=4 docked + legacy desktop bar ON) and then
#      asserts the indicator is UNCHANGED after fresh install (optional,
#      default off), hidden only after explicit opt-in, plus exact
#      restore after uninstall. Without the seed the assertions
#      would pass vacuously on an already-hidden runner.
#   2. The readback script is read-only in its assert phases (no
#      SPI_SET probe that masks product state), asserts
#      HideLanguageIndicatorOptIn and the exact saved Previous* values,
#      bn-BD exact TIP and single 0x0845 profile, and prints the
#      taskbar Input Indicator as [BLOCKED] instead of claiming it
#      hidden: no documented API reports that surface.
#   3. --provision-input persists the loaded settings so the opt-in
#      choice (default off) is written on fresh install, and the
#      typing E2E asserts the unchanged/opt-out state.
#
# Source contract, not runtime proof: the Windows CI run and a real-PC
# visual check of the taskbar are the runtime proof. Wired into
# tests/CMakeLists.txt as indicator_ci_proof_contract; also runnable
# standalone: cmake -P tests/architecture/indicator_ci_proof_contract.cmake

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/.github/workflows/ci-build-and-test.yml" workflow_text)
file(READ "${SOURCE_ROOT}/scripts/windows/test_indicator_state.ps1" indicator_text)
file(READ "${SOURCE_ROOT}/scripts/windows/test_desktop_app_typing.ps1" typing_text)
file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" settings_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/Globals.cpp" globals_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)
file(READ "${SOURCE_ROOT}/src/core/common/Types.h" types_text)
file(READ "${SOURCE_ROOT}/apps/desktop/SettingsWindow.cpp" settings_window_text)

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

# 1: workflow legs, in the installer E2E job.
foreach(phase SeedPreInstall AssertUnchanged AssertOptInHidden AssertRestored)
  require_contains("${workflow_text}" "-Phase ${phase}"
                   "workflow must run the indicator ${phase} leg")
endforeach()
foreach(label fresh-install explicit-select startup-relaunch opt-in uninstall-restore)
  require_contains("${workflow_text}" "-PhaseLabel \"${label}\""
                   "workflow must label the indicator ${label} readback")
endforeach()

# 2: seeded discriminating state, exact readback, honest taskbar split.
require_contains("${indicator_text}" "$script:SeededShowStatus = 4"
                 "pre-install seed must be the visible docked state")
require_contains("${indicator_text}" "PreviousLangBarShowStatusExisted"
                 "saved-state marker must be asserted, not only logged")
require_contains("${indicator_text}" "HideLanguageIndicatorOptIn=$(Format-Value"
                 "opt-in choice must be asserted by value")
require_contains("${indicator_text}" "[BLOCKED] Taskbar Input Indicator"
                 "taskbar indicator must stay an explicit BLOCKED surface")
require_contains("${indicator_text}" "bn-BD" "bn-BD entry must be read back exactly")
# Assert phases must not mutate Windows state to pass: the only
# SPI_SET call site is the pre-install seed.
string(REGEX MATCHALL "SetLegacyLanguageBarEnabled" spi_set_calls "${indicator_text}")
list(LENGTH spi_set_calls spi_set_count)
if(NOT spi_set_count EQUAL 2)
  set(contract_failures
      "${contract_failures}\n  - indicator script must call SetLegacyLanguageBarEnabled only in the seed (definition + seed = 2, found ${spi_set_count})"
  )
endif()
require_absent("${indicator_text}" "Save-WindowShot"
               "log-only decision: no screenshot proof may be claimed or required")

# 3: provision persists the opt-in choice; typing E2E asserts it.
require_contains("${main_text}" "SettingsStore::Save(provisionSettings)"
                 "--provision-input must persist settings so the opt-in choice is written")
require_contains("${typing_text}" "HideLanguageIndicatorOptIn is not persisted as 0"
                 "typing E2E must assert default-off opt-in, not only log it")
require_contains("${typing_text}" "[BLOCKED] Taskbar Input Indicator"
                 "typing E2E must keep the taskbar surface BLOCKED, not PASS")

# 4: Rank-3 guard + registry-wipe regression. An already-hidden state
# must never be captured as the previous state, and no test/workflow
# script may New-Item -Force an existing registry key (the PowerShell
# registry provider deletes all its values, CI 51687328044).
require_contains("${settings_text}" "alreadyHidden"
                 "hide apply must guard against capturing hidden as previous")
require_absent("${workflow_text}" "New-Item -Path $settingsKey -Force"
               "workflow must not wipe HKCU Suborno values before uninstall")
require_absent("${typing_text}" "New-Item -Path $settingsRegistryPath -Force"
               "typing E2E must not wipe HKCU Suborno values")
require_absent("${indicator_text}" "New-Item -Path $script:LangBarKey -Force"
               "indicator seed must not wipe LangBar values")

# 5: CI 51693205779 regressions. External CurrentLayout writes must
# break the revision fast path (Chrome stale layout), capture must
# persist CaptureDiag evidence and be retried on the automatic path,
# and uninstall restore must not abort TIP removal when preservation
# enumeration is untrustworthy.
require_contains("${tsf_text}" "ExternalLayoutModeMatchesMemory"
                 "ReloadSettings fast path must compare layout/mode DWORDs")
require_contains("${globals_text}" "CaptureDiag"
                 "previous-configuration capture must persist evidence")
require_contains("${globals_text}" "PreviousCaptureMissing"
                 "automatic already-default path must retry missing capture")
require_contains("${globals_text}" "0409:00000409"
                 "layout szId parser must accept the langid:klid form EnumEnabledLayoutOrTip returns")
require_contains("${cleanup_text}" "0409:00000409"
                 "uninstall layout szId parser must accept the langid:klid form")
require_contains("${cleanup_text}" "listReplacementSafe"
                 "uninstall restore must skip only list replacement, not TIP removal")


# 6: Optional indicator (user decision): default OFF, explicit opt-in
# only. The old HideLanguageIndicator=1 was persisted as a default, not
# consent, so the opt-in lives under a new registry name and the old
# value is never honoured. Opt-in applies legacy bar ON + ShowStatus
# Hidden (research combination, PC proof still required); capture-once
# Previous* and uninstall restore stay. Settings carries the easy
# Bangla all-languages warning and the Taskbar settings button.
require_contains("${types_text}" "bool hideLanguageIndicator = false;"
                 "indicator hide must default off")
require_contains("${settings_text}" "HideLanguageIndicatorOptIn"
                 "opt-in must use the new consent registry name")
require_contains("${settings_text}" "SetLegacyLanguageBarEnabled(true)"
                 "opt-in must enable the legacy bar (Hidden combination)")
require_absent("${settings_text}" "SetLegacyLanguageBarEnabled(false)"
               "hide path must not force the legacy bar off anymore")
require_contains("${settings_window_text}" "ms-settings:taskbar"
                 "Settings must offer the Windows Taskbar settings button")
require_contains("${settings_window_text}" "সব ভাষা"
                 "Settings must warn in easy Bangla that all languages are affected")
require_contains("${cleanup_text}" "HideLanguageIndicatorOptIn"
                 "uninstall restore must clear the opt-in choice")

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Indicator CI proof contract broken:${contract_failures}")
endif()
message(STATUS "Indicator CI proof contract: PASS")
