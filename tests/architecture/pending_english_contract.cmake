# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the pending deliberate-English choice races
# (slice B):
#   1. GetActiveProfile returns S_FALSE when no profile is active and
#      S_FALSE passes SUCCEEDED(), so a SUCCEEDED() check reads the
#      zeroed profile as "other profile active" and records a pending
#      English choice on plain app close/teardown. Only S_OK proves an
#      incoming profile exists.
#   2. ActivateEx cleared the pending choice unconditionally, so a
#      session activation in any other process (or the host) erased
#      another app's unresolved choice before the watcher saw it.
#      Explicit clear is own-process only.
#   3. The foreground watcher resolved an other-pid pending choice as
#      "app closed" once it was 1500 ms old and reactivated Bangla,
#      while the deliberate-English timer resolved the same state
#      (pending app alive, other foreground) as English. Whichever
#      ran first won. Both paths must agree: alive + matured =
#      English, dead = close, young = hold with a bounded retry.
#   4. The timer fell through to the (now removed) HKL discriminator
#      with a young, stale, own-host, or just-cancelled pending choice,
#      and never
#      reactivated the current foreground after a dead-process
#      cancel, so Bangla could stay off after an app close.
#   5. Watcher/timer read the pending choice twice (own-host check,
#      then resolution), so the value resolved could differ from the
#      value checked. One snapshot per decision.
#
# Source contract, not runtime proof: the Windows E2E Win+Space /
# app-close legs and the PC test are the runtime proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" store_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.h" store_header)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "Pending-English contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "Pending-English contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1: S_FALSE is not "other profile active" at either pending writer.
require_absent("${tsf_text}" "SUCCEEDED(activeResult)"
               "Deactivate must not treat S_FALSE (no active profile) as other-profile")
require_contains("${tsf_text}" "activeResult == S_OK"
                 "Deactivate pending write needs an S_OK active-profile proof")
require_contains("${tsf_text}" "hr == S_OK"
                 "OnActivated NULL-identity pending write needs an S_OK proof")

# 2: explicit clear is own-process only, used by ActivateEx/OnActivated.
require_contains("${tsf_text}" "ClearPendingEnglishChoiceIfOwnProcess"
                 "own-process pending clear helper must exist")
require_contains("${tsf_text}" "pending.processId == GetCurrentProcessId()"
                 "pending clear must be gated on the owning pid")
require_absent(
  "${tsf_text}"
  "TraceTsfActivation(\"ActivateEx begin\");\n  SettingsStore::ClearPendingEnglishChoice();"
  "ActivateEx must not clear another process's pending choice")

# 3: foreground other-pid resolution agrees with the timer.
require_contains("${main_text}" "pending-english-other-pid-alive"
                 "alive other-pid pending must resolve as English in the watcher")
require_contains("${main_text}" "pending-english-other-fg-hold"
                 "young other-pid pending must hold, not clear")
require_contains(
  "${main_text}" "retryForeground_ = foreground;\n              foregroundRetryIndex_ = 0;"
  "other-fg hold must schedule the bounded retry for the held window")

# 4: timer holds/cancels explicitly and reactivates after a close.
require_contains("${main_text}" "pending-english-timer-other-fg-hold"
                 "timer must hold a young other-pid pending before the HKL discriminator")
require_contains("${main_text}" "pending-english-dead-process-cancel"
                 "timer must cancel a dead pending process explicitly")
require_contains("${main_text}" "pending-english-timer-stale"
                 "timer must clear a stale pending choice explicitly")

# 6: one packed token, compare-and-swap clear. The old
# PendingEnglishPid + PendingEnglishTick pair could tear and its
# unconditional clear could erase a newer choice (lost update).
require_contains("${store_header}" "struct PendingEnglishChoice"
                 "pending choice must be one packed token with a generation")
require_contains("${store_text}" "kPendingChoiceValueName"
                 "pending choice must be a single registry value")
require_contains("${store_text}" "NextPendingEnglishGeneration"
                 "each pending write must advance the generation")
require_absent("${store_text}" "SetDword(kLegacyPendingPidValueName"
               "legacy two-DWORD pending pair must never be written again")
require_absent("${main_text}" "ClearPendingEnglishChoice();"
               "host must never clear the pending choice unconditionally")
require_absent("${tsf_text}" "ClearPendingEnglishChoice();"
               "DLL must never clear the pending choice unconditionally")
require_contains("${main_text}" "pending-english-superseded"
                 "a superseded snapshot must abandon the stale decision")

# 5: exactly one pending snapshot per watcher decision (timer +
# foreground handler), never a check-then-reread pair.
string(REGEX MATCHALL "ReadPendingEnglishChoice" main_reads "${main_text}")
list(LENGTH main_reads main_read_count)
if(NOT main_read_count EQUAL 2)
  message(FATAL_ERROR "Pending-English contract broken: main.cpp must snapshot the pending choice "
                      "once per decision (found ${main_read_count} reads, want 2)")
endif()

message(STATUS "Pending-English contract holds")
