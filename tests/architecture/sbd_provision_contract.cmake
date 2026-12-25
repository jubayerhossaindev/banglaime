# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for slice AG residuals:
#   1. The .sbd default claim is decided in the original user's
#      context (native helper via ExecAsOriginalUser), never from the
#      elevated installer's HKCU/UserChoice (the admin account under
#      over-the-shoulder UAC). Foreign UserChoice / per-user Classes /
#      machine Classes associations are preserved; uninstall removes
#      the per-user default only while it is ours and never touches
#      UserChoice; a legacy machine claim is removed only while ours,
#      read from HKLM directly, never the merged HKCR view.
#   2. First-run self-provision: host startup checks this user's
#      DefaultTipConfigured generation marker AND profile enablement
#      evidence, runs the --provision-input path in-process when
#      evidence is missing and Bangla mode is on, respects deliberate
#      English (enable-only), and bounds attempts per generation.
#   3. Staged post-uninstall helper: stale leftovers are swept before
#      staging and never trusted or reused -- staging creates a fresh
#      uniquely named directory (CreateDir fails if it already
#      exists), copies with FailIfExists, and hardens the directory
#      and helper ACLs (Users read+execute only) before the helper
#      can run as the original user; removal retries, and
#      DeinitializeUninstall cleans up on abort paths.
#   4. Indicator live refresh: restore/show paths notify the live
#      language bar (ShowFloating) before the final SPI write, and
#      host startup force-refreshes after activation instead of
#      trusting registry state alone.
#
# Source contract, not runtime proof: OTS-UAC / Run-as-administrator
# CI and PC runs are the runtime proof. Wired into
# tests/CMakeLists.txt as sbd_provision_contract; also runnable
# standalone: cmake -P tests/architecture/sbd_provision_contract.cmake

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/installer/windows/suborno_installer.iss" installer_text)
file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/Globals.cpp" globals_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/Globals.h" globals_header_text)
file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" settings_text)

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

# 1: no elevated claim decision left in the installer.
require_absent("${installer_text}" "ShouldClaimSbdExtension"
               "elevated .sbd claim check must not return")
require_absent("${installer_text}" "FileExts\\.sbd\\UserChoice"
               "elevated installer must not read the per-user UserChoice from its own HKCU")
require_absent("${installer_text}" "Check: ShouldClaimSbdExtension"
               "Registry section must not claim the .sbd default from elevated Setup")
foreach(mode --claim-sbd-association-if-unclaimed --remove-sbd-association-if-ours)
  require_contains("${installer_text}" "${mode}"
                   "installer must invoke the native per-user mode ${mode}")
  require_contains("${cleanup_text}" "${mode}" "helper must implement the per-user mode ${mode}")
endforeach()
require_contains("${installer_text}" "ClaimSbdAssociationForOriginalUser"
                 "install-time .sbd claim must run as the original user")
require_contains("${installer_text}" "RemoveSbdAssociationForOriginalUser"
                 "uninstall-time per-user .sbd removal must run as the original user")
require_contains("${installer_text}" "RegQueryStringValue(HKLM64, 'Software\\Classes\\.sbd'"
                 "legacy machine .sbd claim must be read from HKLM directly, not merged HKCR")
require_absent("${installer_text}" "RegDeleteValue(HKCR64, '.sbd'"
               "merged HKCR .sbd delete could remove the wrong hive's value under OTS UAC")
# Helper foreign-preservation + ours-only removal.
require_contains("${cleanup_text}" "IsForeignSbdProgId(userChoice)"
                 "foreign UserChoice must block the .sbd claim")
require_contains("${cleanup_text}" "IsForeignSbdProgId(perUser)"
                 "foreign per-user Classes default must block the .sbd claim")
require_contains("${cleanup_text}" "IsForeignSbdProgId(machine)"
                 "foreign machine Classes default must block the .sbd claim")
require_contains("${cleanup_text}" "SHCNE_ASSOCCHANGED"
                 ".sbd association change must notify the shell")
require_absent("${cleanup_text}" "RegDeleteKeyValueW(HKEY_CURRENT_USER, kSbdUserChoiceKey"
               "UserChoice must never be deleted by uninstall")

# 2: first-run self-provision evidence, deliberate English, cap.
require_contains("${globals_header_text}" "SelfProvisionInputForCurrentUserIfNeeded"
                 "self-provision API must stay declared with its contract")
require_contains("${globals_text}" "QuerySubornoProfileEnabledForUser"
                 "self-provision must check profile enablement evidence, not the marker alone")
require_contains("${globals_text}" "kMaxSelfProvisionAttempts"
                 "self-provision attempts must stay bounded per generation")
require_contains("${globals_text}" "SelfProvisionAttempts"
                 "self-provision attempt counter must stay persisted")
require_contains("${main_text}" "SelfProvisionInputForCurrentUserIfNeeded(settings_.imeEnabled)"
                 "host startup must run first-run self-provision for this account")

# 3: staged helper leftover handling (slice AK hardening: sweep,
# fresh unique directory, FailIfExists copy, explicit ACLs). A
# pre-existing leftover must never be trusted, reused, or executed.
require_contains(
  "${installer_text}"
  "SweepStaleStagedCleanupHelpers();\n  { Fresh unique staging directory per uninstall."
  "stale staged leftovers must be swept before staging")
require_contains("${installer_text}" "CreateDir(StagingDirectory)"
                 "staging must create a fresh unique directory, never reuse an existing one")
require_contains("${installer_text}" "CopyFile(SourceExecutable, StagedCandidate, True)"
                 "staged copy must fail if the destination already exists")
require_contains("${installer_text}" "HardenStagedCleanupAcl(StagingDirectory, True)"
                 "staging directory ACL must be hardened before the copy")
require_contains("${installer_text}" "HardenStagedCleanupAcl(StagedCandidate, False)"
                 "staged helper ACL must be hardened before it can run")
require_contains("${installer_text}" "never trusted or reused"
                 "a pre-existing staged leftover must never be trusted or reused")
require_absent("${installer_text}" "ForceDirectories(StagingDirectory)"
               "reusing a fixed staging directory trusts a possibly attacker-owned folder")
require_absent("${installer_text}" "CopyFile(SourceExecutable, StagedCandidate, False)"
               "staged copy must never overwrite an existing copy in place")
require_contains("${installer_text}" "DeleteFileWithRetry"
                 "staged helper removal must retry instead of leaving a locked copy")
require_contains("${installer_text}" "procedure DeinitializeUninstall();"
                 "staged helper must be removed on uninstall abort paths too")

# 4: indicator live refresh.
# Evidence update (CI 51672191838/51672827245/51673496725): the
# ShowFloating notify in the uninstall restore flipped the final
# state back to ShowStatus=3/SPI=False after the helper reported
# success; the seeded-state leg proved registry ShowStatus + SPI
# alone hold. Uninstall restore must therefore NOT notify, and must
# convergence-verify both surfaces before dropping the saved state.
require_absent("${cleanup_text}" "NotifyLangBarVisibility(TF_SFT_SHOWNORMAL)"
               "uninstall indicator restore notify flips the restored state back to hidden")
require_absent("${cleanup_text}" "NotifyLangBarVisibility(TF_SFT_DESKBAND)"
               "uninstall indicator restore notify flips the restored state back to hidden")
require_contains("${settings_text}" "NotifyLangBarVisibility(TF_SFT_DESKBAND)"
                 "Settings show path must live-refresh the docked language bar")
# Startup/provision go through ApplyIndicatorForSettings so the
# experimental taskbar-hide opt-in and the standard hide can never
# fight; the standard path inside it must still force the live
# refresh, and the experimental apply must stay host-only.
require_contains(
  "${main_text}" "ApplyIndicatorForSettings(settings_)"
  "host startup must force the indicator live refresh after activation")
require_contains(
  "${main_text}" "ApplyIndicatorForSettings(provisionSettings)"
  "provisioning must force the indicator live refresh")
require_contains(
  "${main_text}"
  "ApplyLanguageIndicatorSetting(settings.hideLanguageIndicator, true)"
  "standard indicator path must force the live refresh")

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "SBD/provision contract broken:${contract_failures}")
endif()
message(STATUS "SBD/provision contract: PASS")
