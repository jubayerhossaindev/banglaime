# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for learnt_choices.tsv cross-process safety
# (slice AJ). Every app hosting the TSF DLL can record a candidate
# choice, so the store must not be an unlocked whole-file rewrite:
#   1. Save/Remove/Clear and the migration rewrite run their
#      read-modify-write under one named mutex (LearntChoicesLock),
#      re-reading inside the lock; a timed-out writer skips its write
#      instead of writing unlocked (lost update).
#   2. Writes replace the file atomically (temp file in the same
#      directory + MoveFileExW REPLACE_EXISTING), never truncating the
#      live store in place (torn read / crash loses every choice).
#   3. Load/parse/serialize are bounded (rows, field bytes, file
#      bytes) and corrupt rows are skipped, not fatal.
#   4. The scoped key format layout=<id>:<rawKeys> and legacy-row
#      supersede/migration semantics stay intact; the migration
#      rewrite merges back rows a peer saved after the snapshot.
#
# Source contract, not runtime proof: the portable parse/serialize
# bounds are unit-tested (test_settings_store.cpp); multi-process
# behaviour still needs Windows/CI + PC proof. Runnable standalone:
# cmake -P tests/architecture/learnt_choices_contract.cmake

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" store_cpp)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.h" store_h)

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

# 1: one named mutex guards every learnt-choices entry point.
require_contains("${store_cpp}" "Local\\\\SubornoIME_LearntChoicesWriter"
                 "learnt-choices named mutex must exist")
foreach(entry IN ITEMS LoadLearntChoices SaveLearntChoice SaveLearntChoices RemoveLearntChoice
                       ClearCandidateChoices)
  string(FIND "${store_cpp}" "SettingsStore::${entry}" entry_at)
  if(entry_at EQUAL -1)
    set(contract_failures "${contract_failures}\n  - ${entry} not found; re-audit")
  else()
    string(SUBSTRING "${store_cpp}" ${entry_at} 1600 entry_block)
    string(FIND "${entry_block}" "LearntChoicesLock" lock_at)
    if(lock_at EQUAL -1)
      set(contract_failures
          "${contract_failures}\n  - ${entry} does not take LearntChoicesLock (unlocked RMW race)")
    endif()
  endif()
endforeach()
require_contains("${store_cpp}" "LoadLearntChoicesLocked(dir)"
                 "writers must re-read inside the lock, not reuse a stale snapshot")

# 2: atomic replace, no in-place truncation of the live store.
require_contains("${store_cpp}" "MOVEFILE_REPLACE_EXISTING"
                 "learnt-choices write must atomically replace the store")
require_absent("${store_cpp}" "std::ofstream out(path"
               "learnt-choices store must not be truncated in place")

# 3: bounds live in the portable header core.
foreach(bound IN ITEMS kMaxLearntChoiceRows kMaxLearntChoiceFieldBytes kMaxLearntChoicesFileBytes
                       ParseLearntChoicesTsv SerializeLearntChoicesTsv)
  require_contains("${store_h}" "${bound}" "portable learnt-choices bound/helper ${bound} missing")
endforeach()

# 4: scoped keys + legacy supersede + migration merge-back.
require_contains("${store_cpp}" "LearntChoiceStorageKey(parts->layout, parts->rawKeys)"
                 "scoped canonical key must be written")
require_contains("${store_cpp}" "map.erase(std::string(parts->rawKeys))"
                 "scoped save must drop the superseded legacy row")
require_contains("${store_cpp}" "merged[key] = chosenUtf8"
                 "migration rewrite must merge back concurrent peer rows")

if(NOT contract_failures STREQUAL "")
  message(FATAL_ERROR "Learnt-choices contract broken:${contract_failures}")
endif()
message(STATUS "Learnt-choices contract: PASS")
