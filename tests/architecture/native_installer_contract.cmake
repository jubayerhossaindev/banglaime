# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
# Full custom native installer contract: seven Direct2D/DirectWrite
# screens, own engine, embedded payload, silent CLI, themes/DPI and
# keyboard/accessibility paths. Screenshot/CI/PC proof remain separate.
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

file(READ "${SOURCE_ROOT}/apps/installer/main.cpp" ui_text)
file(READ "${SOURCE_ROOT}/apps/installer/InstallerEngine.cpp" engine_text)
file(READ "${SOURCE_ROOT}/apps/installer/PayloadArchive.h" payload_text)
foreach(screen Welcome Features Installing Update Done Uninstall UpdateNotification)
  require_contains("${ui_text}" "Screen::${screen}" "screen ${screen}")
endforeach()
foreach(needle IN ITEMS
    "D2D1CreateFactory" "DWriteCreateFactory" "Nirmala UI" "--screenshot="
    "শুরু করুন" "সহজ টাইপিং" "স্মার্ট সাজেশন" "সব অ্যাপে চলে"
    "পুনরায় চালু করার প্রয়োজন নেই" "বাংলা লেখা শুরু করুন"
    "আমার সেটিংস ও ব্যক্তিগত শব্দভাণ্ডার মুছে ফেলুন"
    "ডেস্কটপে সুবর্ণের আইকন রাখুন" "নতুন আপডেট এসেছে"
    "--silent" "--install-dir=" "--log=" "--delete-all-data"
    "--verify-payload" "--elevated-worker" "WM_DPICHANGED"
    "VK_TAB" "applyTheme" "WM_CLOSE" "desktopIconChanged"
    "bengaliVersion" "SetDefaultDllDirectories")
  require_contains("${ui_text}" "${needle}" "native UI/CLI must keep ${needle}")
endforeach()
require_absent("${ui_text}" "২.০" "mockup version must not ship")
require_absent("${ui_text}" "Ctrl+Alt+B" "shortcut not shown to users")
foreach(needle IN ITEMS
    "RunElevatedWorker" "MachineInstall" "MachineUninstall"
    "VerifyTsfRegistration" "WriteUninstallEntry" "RenameAside"
    "ClearStalePendingOperations" "--provision-input"
    "--claim-sbd-association-if-unclaimed" "--restore-default-input"
    "--restore-indicator" "--delete-user-data" "previousRegisteredDll"
    "Rollback hash verification failed" "Uninstall incomplete")
  require_contains("${engine_text}" "${needle}" "native engine must keep ${needle}")
endforeach()
require_contains("${payload_text}" "SUBORNO-PAYLOAD" "embedded payload format")
require_contains("${payload_text}" "Sha256" "payload checksum")
if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "native installer contract broken:${contract_failures}")
endif()
message(STATUS "native installer contract: PASS")
