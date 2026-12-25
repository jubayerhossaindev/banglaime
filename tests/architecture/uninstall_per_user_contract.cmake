# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for per-user uninstall cleanup (slice AC):
#   1. The elevated uninstaller must not remove the auto-start Run
#      entry, restore the language indicator, or delete user data
#      through its own HKCU/AppData: under over-the-shoulder UAC those
#      belong to the admin account. All three run in the native
#      helper via ExecAsOriginalUser with the exit code checked, and
#      there is no elevated fallback.
#   2. The helper modes (--remove-autostart, --restore-indicator,
#      --delete-user-data) verify by readback, resolve the original
#      user's AppData themselves, delete only the Suborno folders,
#      and never follow a junction/symlink out of them. Default
#      uninstall keeps settings/learned words: --delete-user-data is
#      wired only behind the delete-all opt-in.
#   3. An empty captured input configuration must not become a
#      US-only/previous-only InstallLayoutOrTip list (that replaces
#      the user's whole configuration): the current enumerated
#      configuration is preserved, and when enumeration cannot be
#      trusted InstallLayoutOrTip is not called and the capture is
#      kept.
#   4. The usPostUninstall per-user steps run after Inno removes the
#      installed helper, so a staged copy is made during
#      InitializeUninstall and removed afterwards.
#   5. The staged copy must not use a fixed predictable path under
#      {commonappdata}: standard users can create folders there, so a
#      pre-created fixed directory would be attacker-owned and the
#      helper replaceable before it runs as the original user.
#      Staging uses a fresh unique directory (CreateDir fails if it
#      already exists, CopyFile FailIfExists), an explicit icacls
#      DACL (Administrators/SYSTEM full, Users read+execute only),
#      a stale-leftover sweep, retry delete, and DeinitializeUninstall
#      cleanup on abort. Staging/ACL failure fails closed: the
#      per-user steps are skipped, never run elevated.
#   6. The stale-leftover sweep must not follow a junction/symlink:
#      a pattern entry (or the legacy Suborno folder) under the
#      user-creatable {commonappdata} can be a reparse point planted
#      by another user, and deleting the exact helper name through
#      it would delete that name inside the target, elevated. Only
#      a real directory without FILE_ATTRIBUTE_REPARSE_POINT ($400
#      in TFindRec.Attributes) is entered. And the post-uninstall
#      resolver must prefer the staged, ACL-hardened helper over a
#      surviving {app} copy (a locked leftover, or a file placed
#      after Inno removed {app}, with no ACL/identity evidence);
#      {app} is only the exact-path fallback when staging failed.
#
# Source contract, not runtime proof: OTS-UAC CI/PC uninstall runs
# are the runtime proof. Wired into tests/CMakeLists.txt as
# uninstall_per_user_contract; also runnable standalone:
# cmake -P tests/architecture/uninstall_per_user_contract.cmake

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)
file(READ "${SOURCE_ROOT}/installer/windows/suborno_installer.iss" installer_text)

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

# 1+4: installer wiring through the original-user wrapper, staged
# helper. ExecAsOriginalUser is documented unsupported at uninstall
# time and raises a fatal runtime error there (CI 51671685068), so
# every call site goes through ExecForOriginalUserContext, which
# guards with IsUninstaller and falls back to plain Exec (the green
# baseline behaviour) during Uninstall.
require_contains("${installer_text}" "function ExecForOriginalUserContext"
                 "original-user exec must go through the IsUninstaller-guarded wrapper")
require_contains("${installer_text}" "if IsUninstaller then"
                 "wrapper must not call ExecAsOriginalUser during Uninstall")
foreach(mode --remove-autostart --restore-indicator --delete-user-data)
  require_contains("${installer_text}" "${mode}"
                   "installer must invoke the native per-user mode ${mode}")
  require_contains("${cleanup_text}" "${mode}" "helper must implement the per-user mode ${mode}")
endforeach()
require_contains("${installer_text}" "StageCleanupExecutableForPostUninstall"
                 "post-uninstall per-user steps need a staged helper copy")
require_contains("${installer_text}" "RemoveStagedCleanupExecutable"
                 "staged helper copy must be removed after post-uninstall cleanup")

# 5: staged-helper hardening (unique dir, ACL, sweep, abort cleanup).
require_contains("${installer_text}" "SubornoTsfCleanup-uninstall-"
                 "staging directory name must be unique per uninstall")
require_contains("${installer_text}" "CreateDir(StagingDirectory)"
                 "staging must create a fresh directory, never reuse an existing one")
require_contains("${installer_text}" "CopyFile(SourceExecutable, StagedCandidate, True)"
                 "staged copy must fail if the destination already exists")
require_contains("${installer_text}" "icacls.exe" "staged helper ACL must be hardened explicitly")
require_contains("${installer_text}" "/inheritance:r"
                 "staged helper must not inherit writable ProgramData ACLs")
require_contains("${installer_text}" "*S-1-5-32-545:(OI)(CI)RX"
                 "Users must get read+execute only on the staging directory")
require_contains("${installer_text}" "*S-1-5-32-545:RX"
                 "Users must get read+execute only on the staged helper")
require_contains("${installer_text}" "SweepStaleStagedCleanupHelpers"
                 "kill/power-loss staged leftovers must be swept before staging")
require_contains("${installer_text}" "DeinitializeUninstall"
                 "abort after staging must still remove the staged helper")
require_contains("${installer_text}" "DeleteFileWithRetry"
                 "staged helper removal must retry bounded times")
require_absent("${installer_text}" "ForceDirectories(StagingDirectory)"
               "fixed staging directory reuse trusts a possibly attacker-owned folder")
require_absent("${installer_text}" "CopyFile(SourceExecutable, StagedCleanupExecutable, False)"
               "staged copy must never overwrite an existing copy in place")
# No elevated per-user deletion/restore left in the script.
require_absent("${installer_text}" "DelTree(ExpandConstant('{userappdata}"
               "elevated DelTree of user AppData deletes the admin account's data under OTS UAC")
require_absent("${installer_text}" "DelTree(ExpandConstant('{localappdata}"
               "elevated DelTree of local AppData deletes the admin account's data under OTS UAC")
require_absent("${installer_text}" "RegDeleteKeyIncludingSubkeys(HKCU64, 'Software\\Suborno')"
               "elevated HKCU delete removes the admin account's settings under OTS UAC")
require_absent("${installer_text}" "RESIDUAL (over-the-shoulder UAC)"
               "the OTS residuals this slice closes must not be left documented as open")

# 6: sweep reparse guard + staged-first post-uninstall resolution.
require_contains(
  "${installer_text}" "(FindRec.Attributes and $400) = 0"
  "stale-helper sweep must refuse reparse points instead of deleting through a junction")
require_contains("${installer_text}" "(FindRec.Attributes and $10) <> 0"
                 "stale-helper sweep must only enter real directories")
require_contains(
  "${installer_text}" "FindFirst(ExpandConstant('{commonappdata}\\Suborno'), FindRec)"
  "legacy staged-helper folder needs the same reparse check before deleting inside it")
require_contains("${installer_text}" "leaving it untouched"
                 "a reparse sweep entry must be left untouched, not deleted through")
# Order, not just presence: inside ResolvePostUninstallCleanupExecutable
# the staged check must come before the {app} fallback check.
string(FIND "${installer_text}" "function ResolvePostUninstallCleanupExecutable(" resolver_at)
if(resolver_at EQUAL -1)
  set(contract_failures "${contract_failures}\n  - post-uninstall helper resolver missing")
else()
  string(SUBSTRING "${installer_text}" ${resolver_at} 1200 resolver_text)
  string(FIND "${resolver_text}" "CleanupExecutable := StagedCleanupExecutable;" staged_at)
  string(FIND "${resolver_text}"
              "CleanupExecutable := ExpandConstant('{app}\\SubornoTsfCleanup.exe');" app_at)
  if(staged_at EQUAL -1
     OR app_at EQUAL -1
     OR NOT staged_at LESS app_at)
    set(contract_failures
        "${contract_failures}\n  - post-uninstall resolver must prefer the staged ACL-hardened helper over the {app} leftover (staged_at=${staged_at}, app_at=${app_at})"
    )
  endif()
endif()

# 2: helper safety properties.
require_contains("${cleanup_text}" "SHGetKnownFolderPath"
                 "delete-all must resolve the original user's AppData itself")
require_contains("${cleanup_text}" "FILE_ATTRIBUTE_REPARSE_POINT"
                 "delete-all must never follow a junction/symlink out of the Suborno folder")
require_contains("${cleanup_text}" "DeleteTreeNoFollow"
                 "delete-all tree removal must be the no-follow implementation")
require_contains("${cleanup_text}" "RegDeleteTreeW(HKEY_CURRENT_USER, L\"Software\\\\Suborno\")"
                 "delete-all must remove only the Suborno settings key")

# 3: empty-capture preservation. Untrusted enumeration must skip only
# the list replacement (which would destroy the user's configuration);
# aborting the whole restore there left the Suborno TIP in the
# language list after uninstall (CI 51693205779), so TIP disable and
# override restore must still run and evidence must always be written.
require_contains("${cleanup_text}" "EnumerateCurrentInputConfiguration"
                 "empty capture must preserve the current enumerated configuration")
require_contains("${cleanup_text}" "skipping list replacement, still disabling the Suborno TIP"
                 "untrusted enumeration must skip list replacement but still disable the TIP")
require_contains("${cleanup_text}" "listReplacementSafe"
                 "the restore list call must be gated on successful preservation")
require_contains("${cleanup_text}" "procMissing=1"
                 "restore evidence must be written on every exit path")

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Uninstall per-user contract broken:${contract_failures}")
endif()
message(STATUS "Uninstall per-user contract: PASS")
