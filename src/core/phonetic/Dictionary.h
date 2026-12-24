// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SUBORNO_CORE_PHONETIC_DICTIONARY_H
#define SUBORNO_CORE_PHONETIC_DICTIONARY_H

#include <cstddef>
#include <cstdint>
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

  // Source-of-truth text form: one `key<TAB>value` rule per line
  // (resources/dictionaries/ac.tsv). Same all-or-nothing contract and
  // last-duplicate-wins rule as the JSON loader.
  bool LoadFromTsvString(std::string_view tsvContent);

  // Runtime binary form (SUBAC001): a double-array trie over rule keys
  // plus a front-coded string pool for keys and values, FNV-1a
  // checksummed. Loading validates the header and checksum and keeps
  // the bytes; lookups walk the trie directly with no parse step and
  // no per-entry allocation. A malformed pack changes nothing.
  bool LoadFromPackBytes(std::string_view packBytes);

  // Builds the binary pack for a rule table. Deterministic: identical
  // tables produce byte-identical packs.
  [[nodiscard]] static std::string
  BuildPack(const std::unordered_map<std::string, std::string> &entries);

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
  [[nodiscard]] bool PackLookup(std::string_view key, std::string &output) const;
  [[nodiscard]] std::vector<std::string> PackKeysWithPrefix(std::string_view prefix,
                                                            std::size_t maxResults) const;
  [[nodiscard]] std::unordered_map<std::string, std::string> PackSnapshot() const;

  mutable std::shared_mutex gate_;
  // Non-empty only in pack mode; table_/keyIndex_ are then empty and
  // every read is answered from these bytes.
  std::string packBytes_;
  std::size_t packEntryCount_ = 0;
  // Section offsets validated once at load; lookups never re-validate
  // or re-checksum the pack on the keystroke path.
  struct PackSections {
    std::uint32_t entryCount = 0;
    std::uint32_t nodeCount = 0;
    std::uint32_t poolCount = 0;
    std::uint32_t terminalCount = 0;
    std::size_t nodesOffset = 0;
    std::size_t terminalsOffset = 0;
    std::size_t entriesOffset = 0;
    std::size_t poolBlocksOffset = 0;
    std::size_t poolOffset = 0;
    std::size_t bodySize = 0;
  };
  PackSections packSections_{};
  std::unordered_map<std::string, std::string> table_;
  // Sorted mirror of the table keys for prefix range lookup, kept in
  // step with the table by every mutating operation under gate_.
  std::vector<std::string> keyIndex_;
  bool ready_ = false;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_DICTIONARY_H
