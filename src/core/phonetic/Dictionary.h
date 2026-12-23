// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SUBORNO_CORE_PHONETIC_DICTIONARY_H
#define SUBORNO_CORE_PHONETIC_DICTIONARY_H

#include <cstddef>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace suborno::engine {

// Thread-safe store for auto-correct rules: a flat map from a typed word to
// the text it should become. Rules arrive as one JSON object whose keys and
// values are all strings (the ac.json shape); anything else is refused as a
// whole, leaving whatever was loaded before untouched.
class AutoCorrectDictionary {
public:
  AutoCorrectDictionary() = default;

  // Reads the file at a UTF-8 path and loads it as JSON. A file that cannot
  // be opened, or whose contents are not a valid rule object, changes
  // nothing and reports failure.
  bool LoadFromFile(const std::string &path);

  // Replaces every rule with the parsed object on success. On failure the
  // previous rules and the loaded flag survive exactly as they were. When a
  // key repeats inside the object, the last occurrence wins, matching how
  // older releases appended overrides to a user's file.
  bool LoadFromJsonString(std::string_view jsonContent);

  // Drops all rules and marks the dictionary as not loaded.
  void Clear();

  // On a hit, copies the mapped text into output and returns true. On a
  // miss, output is left alone and the result is false.
  bool Lookup(std::string_view key, std::string &output) const;

  // Decides what a typed word turns into. The result is true only for a
  // literal rule, one whose mapped text equals the input itself, which
  // callers treat as "leave this word exactly as typed". A rule that maps
  // the word to something else, an unknown word, and the disabled case all
  // return false; output then holds the replacement, or the input itself
  // when there is no replacement to apply.
  bool ResolveAutoCorrect(std::string_view input, std::string &output, bool enabled) const;

  // Inserts or replaces one rule and marks the dictionary as loaded.
  void SetEntry(std::string key, std::string value);

  // A detached copy of every rule; editing it cannot affect the store.
  std::unordered_map<std::string, std::string> SnapshotEntries() const;

  std::size_t Size() const;
  bool IsLoaded() const;

  // Keys strictly longer than the prefix that begin with it, closest
  // completions first: shorter keys before longer ones, lexicographic
  // order breaking ties, at most maxResults of them. The exact key is
  // left out because it is already the primary candidate, and an empty
  // prefix (or a zero limit) yields nothing. A sorted key index keeps
  // this a range lookup instead of a full scan on every keystroke.
  std::vector<std::string> FindKeysWithPrefix(std::string_view prefix,
                                              std::size_t maxResults) const;

private:
  mutable std::shared_mutex gate_;
  std::unordered_map<std::string, std::string> table_;
  // Sorted mirror of the table keys for prefix range lookup, kept in
  // step with the table by every mutating operation under gate_.
  std::vector<std::string> keyIndex_;
  bool ready_ = false;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_DICTIONARY_H
