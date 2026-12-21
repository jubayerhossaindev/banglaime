// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived in part from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace suborno::engine {

class AutoCorrectDictionary {
public:
  AutoCorrectDictionary() = default;

  bool LoadFromFile(const std::string &path);
  bool LoadFromJsonString(std::string_view jsonContent);
  void Clear();

  // Returns true if entry exists. Sets output to mapped string.
  bool Lookup(std::string_view key, std::string &output) const;

  // Compatibility semantics with ac.json:
  // - If entry exists and input == mapped (e.g. "xD":"xD"), returns true (literal passthrough).
  // - If entry exists and input != mapped (e.g. "wifi":"waifai"), sets output="waifai" and returns
  // false.
  // - If not found, sets output=input and returns false.
  bool ResolveAutoCorrect(std::string_view input, std::string &output, bool enabled) const;

  void SetEntry(std::string key, std::string value);
  std::unordered_map<std::string, std::string> SnapshotEntries() const;
  size_t Size() const;
  bool IsLoaded() const;

  // Keys strictly longer than `prefix` that start with it, ranked by
  // (key length, lexicographic order) so the closest completions come
  // first, truncated to `maxResults`. The exact key itself is excluded:
  // it is already the primary candidate. Backed by a sorted key index,
  // so lookup is O(log n + matches) instead of a full dictionary scan
  // on every keystroke. Returns empty for an empty prefix.
  std::vector<std::string> FindKeysWithPrefix(std::string_view prefix, size_t maxResults) const;

private:
  mutable std::shared_mutex mutex_;
  std::unordered_map<std::string, std::string> entries_;
  // Sorted mirror of entries_ keys for prefix range lookup. Kept in
  // sync under mutex_ by LoadFromJsonString, SetEntry, and Clear.
  std::vector<std::string> sortedKeys_;
  bool loaded_ = false;
};

} // namespace suborno::engine
