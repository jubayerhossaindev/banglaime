# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for slice Q (composition context mismatch +
# commit-failure engine staleness):
#   1. A composition belongs to the ITfContext that started it. A key
#      arriving in a different context (focus moved, push/pop context,
#      or the focus-loss commit was refused) must never reuse that
#      composition: EnsureComposition used to return S_OK for any
#      existing composition, so SetCompositionText wrote the old
#      context's range with the new context's edit cookie.
#   2. OnCompositionTerminated for a composition that is no longer
#      current (abandoned after a context mismatch) must not cancel
#      the engine or clear a newer composition.
#   3. A failed commit/candidate/cancel write must not leave the
#      engine holding the raw keys: every later space retried the
#      same failing write and the next word merged into the stale
#      composition. The visible text is ended as-is and the engine
#      is cleared before the failure is reported.
#
# Source contract, not runtime proof: the Windows E2E typing legs and
# the PC test are the runtime proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.h" tsf_header)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "Composition-context contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "Composition-context contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1: context identity is checked (IUnknown identity, not just the
# stored interface pointer) and a mismatch drops the stale state
# before any edit-session work in the new context.
require_contains("${tsf_header}" "DropCompositionIfContextMismatch"
                 "mismatch guard must be declared")
require_contains("${tsf_text}" "SameComObject(pContext_, pContext)"
                 "composition context must be compared by COM identity")
require_contains(
  "${tsf_text}"
  "DropCompositionIfContextMismatch(pContext);\n  if (pComposition_)\n    return S_OK;"
  "EnsureComposition must drop a mismatched composition before reusing an existing one")
require_contains("${tsf_text}" "DropCompositionIfContextMismatch(pContext);"
                 "edit-session entry points must drop a mismatched composition first")

# 2: termination of a non-current composition is ignored.
require_contains("${tsf_text}" "SameComObject(pComposition_, pComposition)"
                 "OnCompositionTerminated must check which composition terminated")
require_contains("${tsf_text}" "composition-terminated-non-current-ignored"
                 "non-current termination must be traced and ignored")

# 3: failed commit-family writes clear the engine instead of
# returning with the raw keys still held.
require_contains("${tsf_header}" "ClearStateAfterFailedCommit"
                 "failed-commit cleanup must be declared")
string(REGEX MATCHALL "ClearStateAfterFailedCommit\\(ec, pContext\\)" cleanup_calls "${tsf_text}")
list(LENGTH cleanup_calls cleanup_count)
if(cleanup_count LESS 3)
  message(FATAL_ERROR "Composition-context contract broken: commit, candidate-select and cancel "
                      "failures must all clear state (found ${cleanup_count} cleanup sites)")
endif()
require_contains("${tsf_text}" "deactivate-commit-failed"
                 "Deactivate must drop engine state when its commit did not run")

message(STATUS "Composition-context contract OK (${cleanup_count} failed-write cleanup sites)")
