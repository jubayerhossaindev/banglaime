# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
# Upgrade must never block on mapped TSF DLL/assets, close user apps,
# demand restart, or delete settings/learned words. Runtime proof is
# the locked-DLL CI E2E plus real-PC upgrade; this is source contract.
if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()
set(contract_failures "")
function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    set(contract_failures "${contract_failures}\n  - ${label} (missing: ${needle})" PARENT_SCOPE)
  endif()
endfunction()
function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    set(contract_failures "${contract_failures}\n  - ${label} (found: ${needle})" PARENT_SCOPE)
  endif()
endfunction()

file(READ "${SOURCE_ROOT}/apps/installer/InstallerEngine.cpp" engine_text)
file(READ "${SOURCE_ROOT}/apps/installer/main.cpp" ui_text)
file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)
foreach(needle IN ITEMS
    "still being used by one or more applications"
    "close those applications, then retry"
    "Close text applications and retry"
    "--graceful-only"
    "need to restart your computer")
  require_absent("${engine_text}" "${needle}" "upgrade block/restart wording must not return")
  require_absent("${ui_text}" "${needle}" "upgrade block/restart wording must not reach UI")
endforeach()
require_contains("${engine_text}" "RenameAside" "old files renamed aside")
require_contains("${engine_text}" ".delete-" "unique renamed backup names")
require_contains("${engine_text}" "QuitHost(installDir, logger, false)" "only own host best-effort quit")
require_contains("${engine_text}" "ClearStalePendingOperations" "stale pending entries cleared")
require_contains("${engine_text}" "সেটিংস ও শেখা শব্দ নিরাপদ" "calm settings-safe failure")
require_contains("${cleanup_text}" "--rename-dlls-for-uninstall" "locked DLL rename helper remains")
string(FIND "${engine_text}" "int MachineInstall" install_at)
string(FIND "${engine_text}" "int MachineUninstall" uninstall_at)
if(install_at EQUAL -1 OR uninstall_at EQUAL -1 OR NOT install_at LESS uninstall_at)
  set(contract_failures "${contract_failures}\n  - MachineInstall body not found")
else()
  math(EXPR install_len "${uninstall_at} - ${install_at}")
  string(SUBSTRING "${engine_text}" ${install_at} ${install_len} install_text)
  require_absent("${install_text}" "--delete-user-data" "upgrade must never delete user data")
endif()
require_contains("${ui_text}" "কেন সুবর্ণ বেছে নেবেন" "features screen")
require_contains("${ui_text}" "পুনরায় চালু করার প্রয়োজন নেই" "no-restart update screen")
require_contains("${ui_text}" "আমার" "amar example")
if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Installer upgrade no-block contract broken:${contract_failures}")
endif()
message(STATUS "Installer upgrade no-block contract: PASS")
