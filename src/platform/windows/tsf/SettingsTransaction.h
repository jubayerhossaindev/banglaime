// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_PLATFORM_WINDOWS_TSF_SETTINGS_TRANSACTION_H
#define SUBORNO_PLATFORM_WINDOWS_TSF_SETTINGS_TRANSACTION_H

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace suborno::tsf {

// Applies a batch of settings writes as one logical transaction so a failure
// part-way through never leaves a partially saved state behind (BUG-027).
//
// Contract for the callables:
//   snapshot(entry, std::optional<SnapshotValue> &out) -> bool
//     Captures the entry's current persisted value into `out`, or sets `out`
//     to std::nullopt when no value is persisted yet. Returns false when the
//     current value cannot be captured; the transaction then aborts before
//     writing anything, so the previous state stays untouched.
//   apply(entry) -> bool
//     Persists the entry's new value. Returns false on failure.
//   restore(entry, const std::optional<SnapshotValue> &snapshot) -> bool
//     Puts back the captured value, or removes the persisted value when the
//     snapshot is std::nullopt. Best effort: every written entry is restored
//     even if an earlier restore fails.
//
// Entries are applied in order. On the first apply failure, the failed entry
// and every entry written before it are restored in reverse order and the
// function returns false. Returns true only when every entry was applied.
template <typename Entry, typename SnapshotValue, typename Snapshot, typename Apply,
          typename Restore>
bool ApplySettingsTransaction(const std::vector<Entry> &entries, Snapshot snapshot, Apply apply,
                              Restore restore) {
  std::vector<std::optional<SnapshotValue>> snapshots;
  snapshots.reserve(entries.size());
  for (const Entry &entry : entries) {
    std::optional<SnapshotValue> captured;
    if (!snapshot(entry, captured)) {
      return false;
    }
    snapshots.push_back(std::move(captured));
  }

  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (!apply(entries[i])) {
      // Restore the failed entry as well: a failed write is not guaranteed
      // to have left the previous value untouched on every backend, and
      // restoring it is idempotent when it did.
      for (std::size_t j = i + 1; j-- > 0;) {
        static_cast<void>(restore(entries[j], snapshots[j]));
      }
      return false;
    }
  }
  return true;
}

} // namespace suborno::tsf

#endif // SUBORNO_PLATFORM_WINDOWS_TSF_SETTINGS_TRANSACTION_H
