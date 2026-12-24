# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the Windows default-input-method override
# (HKCU\Control Panel\International\User Profile\InputMethodOverride),
# slice R:
#   1. Explicit Top Bar Borno/Avro select and install provision set the
#      Suborno override and verify it by readback, even when the
#      InstallLayoutOrTip/SetDefaultLayoutOrTip enumeration readback
#      has not caught up (isDefault false). The override is the
#      documented default a fresh app thread starts from; gating it on
#      the enumeration alone reopens the real-PC empty-override bug.
#   2. Automatic watcher/startup paths never force the override: a
#      deliberate later English/other override choice must survive
#      foreground changes and host startup while Bangla mode is on.
#   3. The previous override is captured once, and a capture failure
#      aborts the overwrite instead of destroying the user's value.
#   4. Reads are dynamically sized: a previous value longer than a
#      fixed 192-wchar buffer is restored, not misread as absent and
#      deleted; no wcslen/_wcsicmp scans an unterminated buffer.
#   5. Uninstall restores the captured previous override (or removes
#      the override when nothing was captured) only while it still
#      points at Suborno, verifies by readback, and keeps the capture
#      when the restore cannot be proven.
#
# Source contract, not runtime proof: CI desktop-typing override
# readback and the PC test are the runtime proof. Wired into
# tests/CMakeLists.txt as default_override_contract; also runnable
# standalone: cmake -P tests/architecture/default_override_contract.cmake

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/Globals.cpp" globals_text)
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

# 1: explicit/install paths set + readback the override even when the
# enumeration readback is not (yet) default.
require_contains("${globals_text}" "(isDefault || explicitUserAction || forceReinstall)"
                 "explicit/install override set must not be gated on enumeration isDefault")

# 2: the automatic fast path (already-default, non-explicit) must not
# rewrite the override on watcher/startup calls.
string(FIND "${globals_text}" "if (isDefault && !explicitUserAction && !forceReinstall)" fast_at)
if(fast_at EQUAL -1)
  set(contract_failures
      "${contract_failures}\n  - automatic fast path not found; re-audit override callers")
else()
  string(SUBSTRING "${globals_text}" ${fast_at} 1200 fast_block)
  string(FIND "${fast_block}" "EnsureDefaultInputMethodOverride" fast_override_at)
  if(NOT fast_override_at EQUAL -1)
    set(contract_failures
        "${contract_failures}\n  - automatic watcher/startup fast path forces the override, overriding a deliberate English/other choice"
    )
  endif()
endif()

# 3: capture-once with failure aborting the overwrite (no data loss).
require_contains(
  "${globals_text}" "CapturePreviousOverride"
  "previous-override capture must be a checked step whose failure aborts the overwrite")

# 4: dynamically sized override read in the product path.
require_absent(
  "${globals_text}" "std::array<wchar_t, 192> value"
  "override read must not use a fixed 192-wchar buffer (long previous value misread as absent)")

# 5: uninstall restore is dynamic, readback-verified, and gates the
# success result (so the capture is only cleared after proven restore).
require_contains("${cleanup_text}" "ReadRegistryStringValue"
                 "uninstall override restore must use the dynamic registry string reader")
require_contains("${cleanup_text}" "overrideRestored"
                 "uninstall success must be gated on the verified override restore")
require_absent("${cleanup_text}" "std::array<wchar_t, 192> previousOverride"
               "uninstall must not read the captured override into a fixed 192-wchar buffer")

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Default-override contract broken:${contract_failures}")
endif()
message(STATUS "Default-override contract: PASS")
