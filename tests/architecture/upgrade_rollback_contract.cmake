# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the transactional-upgrade residual
# (docs/TRANSACTIONAL_UPGRADE_DESIGN.md):
#   1. Implemented minimal slice: when upgrade preparation fails after
#      unregistration (unregister itself fails, or rename-aside fails),
#      the previous TSF registration is restored from the canonical
#      {app}\SubornoIME.dll path and verified by registry readback,
#      with an honest message either way. Uninstall never restores.
#   2. Invariants the full backup/journal design must keep: final DLL
#      name exactly SubornoIME.dll (no versioned side-by-side name),
#      upgrade never closes or blocks on user applications (rename-aside
#      instead; see installer_upgrade_no_block_contract), CloseApplications=no,
#      regsvr32 only ever passed a
#      canonical {app} or embedded-bootstrap path.
#   3. Honesty pin: until the full design lands, the installer must
#      keep stating that the upgrade is not transactional. Whoever
#      implements the journal/backup design updates this contract and
#      that comment together, with the CI legs from the design doc.
#   4. The design doc must keep naming the journal, commit point,
#      DeinitializeSetup rollback, kill/power-loss recovery, and the
#      CI legs, so the remaining window cannot silently disappear.
#
# Source contract, not runtime proof: ISCC compile, the Windows
# installer E2E legs, and real-PC upgrade proof are the runtime
# evidence. Wired into tests/CMakeLists.txt as
# upgrade_rollback_contract; also runnable standalone:
# cmake -P tests/architecture/upgrade_rollback_contract.cmake

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/installer/windows/suborno_installer.iss" installer_text)
file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)
file(READ "${SOURCE_ROOT}/docs/TRANSACTIONAL_UPGRADE_DESIGN.md" design_text)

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

# 2: final DLL name and installer-wide invariants.
require_contains("${installer_text}" "#define MyTsfDllName \"SubornoIME.dll\""
                 "installed TSF DLL name must stay exactly SubornoIME.dll")
require_absent("${installer_text}" "SubornoIME-"
               "no versioned side-by-side DLL name may dodge the in-use problem")
require_contains("${installer_text}" "CloseApplications=no"
                 "Setup must not force-close applications")
require_contains("${installer_text}" "--rename-for-upgrade"
                 "upgrade must rename old binaries aside, never close user apps")
require_absent("${installer_text}" "still being used by one or more applications"
               "upgrade must not block with the still-being-used message")
require_contains("${installer_text}" "does not make the upgrade transactional"
                 "residual honesty comment must stay until the full design lands")
require_contains("${installer_text}" "docs/TRANSACTIONAL_UPGRADE_DESIGN.md"
                 "installer must point at the transactional design doc")

# Helper: the diagnostic graceful-only mode still returns before any
# force-close prompt, and the rename capability the backup design
# builds on still exists.
string(FIND "${cleanup_text}" "if (gracefulOnly)" graceful_at)
string(FIND "${cleanup_text}" "RmForceShutdown" force_at)
if(graceful_at EQUAL -1
   OR force_at EQUAL -1
   OR NOT graceful_at LESS force_at)
  set(contract_failures
      "${contract_failures}\n  - graceful-only must fail closed before any RmForceShutdown (graceful_at=${graceful_at}, force_at=${force_at})"
  )
endif()
require_contains("${cleanup_text}" "MoveFileExW"
                 "mapped-DLL rename capability must remain available")
require_contains("${cleanup_text}" "--rename-dlls-for-uninstall"
                 "uninstall rename-then-delete policy must remain")

# 1: restore function exists, canonical path only, readback-verified.
require_contains(
  "${installer_text}" "function RestorePreviousTsfRegistration(var Attempted: Boolean): Boolean;"
  "upgrade Prepare-failure restore must exist")
string(FIND "${installer_text}" "function RestorePreviousTsfRegistration(" restore_at)
if(restore_at EQUAL -1)
  set(contract_failures "${contract_failures}\n  - restore function missing")
else()
  string(SUBSTRING "${installer_text}" ${restore_at} 2600 restore_text)
  require_contains("${restore_text}" "DllPath := ExpandConstant('{app}\\{#MyTsfDllName}');"
                   "restore must register only the canonical {app} DLL path")
  require_contains("${restore_text}" "Previous Suborno TSF registration restored and verified."
                   "restore must verify by registry readback before claiming success")
  require_absent("${restore_text}" "PreviousDllPath"
                 "restore must never pass a registry-derived path to regsvr32")
endif()

# 1: both Prepare failure branches restore, upgrade-only. Extract the
# PrepareExistingSubornoInstallation body and check call sites there.
string(FIND "${installer_text}" "function PrepareExistingSubornoInstallation(" prepare_at)
string(FIND "${installer_text}" "function PrepareToInstall(" prepare_end_at)
if(prepare_at EQUAL -1
   OR prepare_end_at EQUAL -1
   OR NOT prepare_at LESS prepare_end_at)
  set(contract_failures
      "${contract_failures}\n  - PrepareExistingSubornoInstallation body not found (prepare_at=${prepare_at}, prepare_end_at=${prepare_end_at})"
  )
else()
  math(EXPR prepare_len "${prepare_end_at} - ${prepare_at}")
  string(SUBSTRING "${installer_text}" ${prepare_at} ${prepare_len} prepare_text)
  string(REGEX MATCHALL "RestorePreviousTsfRegistration\\(RestoreAttempted\\)" restore_calls
               "${prepare_text}")
  list(LENGTH restore_calls restore_call_count)
  if(NOT restore_call_count EQUAL 2)
    set(contract_failures
        "${contract_failures}\n  - both unregister-failure and delete-failure branches must restore (found ${restore_call_count} call sites)"
    )
  endif()
  string(REGEX MATCHALL "if AllowBootstrap then" bootstrap_guards "${prepare_text}")
  list(LENGTH bootstrap_guards bootstrap_guard_count)
  if(bootstrap_guard_count LESS 2)
    set(contract_failures
        "${contract_failures}\n  - restore must be upgrade-only, guarded by AllowBootstrap (found ${bootstrap_guard_count} guards)"
    )
  endif()
  require_contains("${prepare_text}" "The previous Suborno registration was restored"
                   "restored state must be reported honestly to the user")
  require_contains("${prepare_text}" "The previous registration could not be restored"
                   "failed restore must be reported honestly, not hidden")
endif()

# 4: design doc keeps the full transaction shape and CI legs named.
foreach(
  term
  "journal"
  "DeinitializeSetup"
  "commit"
  "power loss"
  "Kill during copy"
  "Provisioning failure"
  "PendingFileRenameOperations"
  "Real-PC proof still owed")
  require_contains("${design_text}" "${term}" "design doc must keep covering: ${term}")
endforeach()

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Upgrade rollback contract broken:${contract_failures}")
endif()
message(STATUS "Upgrade rollback contract: PASS")
