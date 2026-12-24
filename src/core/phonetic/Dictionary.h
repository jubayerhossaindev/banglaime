// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SUBORNO_CORE_PHONETIC_DICTIONARY_H
#define SUBORNO_CORE_PHONETIC_DICTIONARY_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace suborno::engine {

// Thread-safe store for auto-correct rules: a flat map from a typed word to
// the text it should become. Rules arrive as one JSON object whose keys and
// values are all strings (the legacy JSON shape); anything else is refused as a
// whole, leaving whatever was loaded before untouched.
class AutoCorrectDictionary {
public:
  AutoCorrectDictionary() = default;

  // Reads the file at a UTF-8 path (binary by magic header, else
  // .tsv as TSV and anything else as JSON). Only regular files up
  // to 128 MiB are considered (text forms up to 64 MiB); a
  // directory, device, FIFO, oversized file, or invalid contents
  // change nothing and report failure.
  bool LoadFromFile(const std::string &path);

  // Replaces every rule with the parsed object on success (at most
  // 64 MiB and 4M pairs). On failure the
  // previous rules and the loaded flag survive exactly as they were. When a
  // key repeats inside the object, the last occurrence wins, matching how
  // older releases appended overrides to a user's file.
  bool LoadFromJsonString(std::string_view jsonContent);

  // Source-of-truth text form (resources/dictionaries/autocorrect.tsv,
  // the AutoCorrect dictionary, 386 rules, distinct from the
  // suggestion lexicon.tsv): '#'
  // comment lines, then one `key<TAB>value[<TAB>weight[<TAB>flags]]`
  // rule per line -- the same grammar dictc compiles, so a document
  // one side accepts is never refused by the other. Same
  // all-or-nothing contract, 64 MiB / 4M-row caps, and
  // last-duplicate-wins rule as the JSON loader.
  bool LoadFromTsvString(std::string_view tsvContent);

  // Runtime binary form (SUBAC001): a double-array trie over rule keys
  // plus a front-coded string pool for keys and values, FNV-1a
  // checksummed. Loading refuses packs over 128 MiB or 4M entries,
  // validates the header and checksum, and keeps
  // the bytes; lookups walk the trie directly with no parse step and
  // no per-entry allocation. A malformed pack changes nothing.
  bool LoadFromPackBytes(std::string_view packBytes);

  // Builds the binary pack for a rule table. Deterministic: identical
  // tables produce byte-identical packs.
  [[nodiscard]] static std::string
  BuildPack(const std::unordered_map<std::string, std::string> &entries);

  // Runtime binary form (.sbd, the dictc output): records sorted by
  // key over a raw string pool, FNV-1a checksummed. This is the
  // benchmark winner over the double-array pack -- load is a memory
  // mapping with no parse or copy, exact lookup is a binary search
  // comparing pool bytes directly (no decode, no allocation), and a
  // prefix is one contiguous range of the sorted records.
  struct SbdEntry {
    std::string key;
    std::string value;
    // Quantized ranking weight, 0-255 (source weight 0-1000 scaled).
    std::uint8_t weightQ = 128;
    // Bit 0: literal rule (key == value, leave the word as typed).
    std::uint8_t flags = 0;
  };

  // Builds the .sbd image for a rule table. Deterministic: identical
  // tables produce byte-identical images. Duplicate keys keep the
  // last entry, matching the text loaders.
  [[nodiscard]] static std::string BuildSbd(std::span<const SbdEntry> entries);
  [[nodiscard]] static std::string
  BuildSbd(const std::unordered_map<std::string, std::string> &entries);

  // Loads a .sbd image held in memory (copied). Images over
  // 128 MiB are refused before the copy; a malformed image
  // changes nothing and reports failure.
  bool LoadFromSbdBytes(std::string_view sbdBytes);

  // Loads a .sbd image as a zero-copy view; owner keeps the bytes
  // (normally a MappedFile) alive for as long as lookups use them.
  bool LoadFromSbd(std::span<const std::byte> sbdBytes, std::shared_ptr<const void> owner);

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
  // order breaking ties, at most maxResults of them (clamped to
  // 1024; selection storage is bounded by the clamp however wide
  // the prefix range is). The exact key is
  // left out because it is already the primary candidate, and an empty
  // prefix (or a zero limit) yields nothing. A sorted key index keeps
  // this a range lookup instead of a full scan on every keystroke.
  std::vector<std::string> FindKeysWithPrefix(std::string_view prefix,
                                              std::size_t maxResults) const;

private:
  [[nodiscard]] bool PackLookup(std::string_view key, std::string &output) const;
  [[nodiscard]] bool SbdLookup(std::string_view key, std::string &output) const;
  [[nodiscard]] std::vector<std::string> SbdKeysWithPrefix(std::string_view prefix,
                                                           std::size_t maxResults) const;
  [[nodiscard]] std::unordered_map<std::string, std::string> SbdSnapshot() const;
  // Drops the .sbd view. Caller holds gate_.
  void ClearSbdLocked();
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
  // Non-empty only in .sbd mode; table_/keyIndex_/packBytes_ are then
  // empty and every read is answered from this view. sbdOwner_ keeps
  // the mapping (or the copied bytes) alive behind the view.
  std::shared_ptr<const void> sbdOwner_;
  std::string_view sbdBytes_;
  std::size_t sbdEntryCount_ = 0;
  std::size_t sbdRecordsOffset_ = 0;
  std::size_t sbdPoolOffset_ = 0;
  std::unordered_map<std::string, std::string> table_;
  // Sorted mirror of the table keys for prefix range lookup, kept in
  // step with the table by every mutating operation under gate_.
  std::vector<std::string> keyIndex_;
  bool ready_ = false;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_DICTIONARY_H
