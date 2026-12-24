// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Dictionary.h"

#include "MappedFile.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace suborno::engine {
namespace {

// Loader bounds. Text forms (JSON/TSV) cap at 64 MiB like the
// suggestion TSVs; binary forms (SUBAC001/.sbd) at 128 MiB, since a
// full-size .sbd record section alone is 64 MiB at the entry cap.
// Every loader checks its byte cap before copying, parsing, or
// checksumming, and the entry cap before building a rule table, so
// a hostile or corrupt file cannot amplify into unbounded memory
// on the 4 GB machines this IME targets. The shipped dictionary
// is ~6 KB of TSV; these caps are growth headroom, not targets.
constexpr std::size_t kMaxTextBytes = 64ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxBinaryBytes = 128ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxDictionaryEntries = 4000000;
// The same caps bind the growth paths, not just the loaders:
// SetEntry refuses past the entry cap (and past the .sbd u16 field
// width, so every stored rule stays representable in the runtime
// image), and the image builders refuse to emit an image the
// loaders would reject for size or entry count.
constexpr std::size_t kMaxSbdFieldBytes = 0xffffU;
// Top-K bound for prefix completion: the widest caller asks for 16
// keys, so 1024 is generous; clamping keeps selection arithmetic
// (partial_sort offsets, reserves) from wrapping on a huge limit.
constexpr std::size_t kMaxTopK = 1024;

std::size_t ClampTopK(std::size_t maxResults) {
  return std::min(maxResults, kMaxTopK);
}

// Prefix-completion ranking: shorter keys first, lexicographic
// order breaking ties.
bool CloserFirst(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return left.size() < right.size();
  }
  return left < right;
}

// Ranking-key extractor for the three prefix-scan candidate types:
// table pointers, pack-owned strings, and .sbd pool views.
struct KeyView {
  std::string_view operator()(const std::string *key) const {
    return *key;
  }
  std::string_view operator()(const std::string &key) const {
    return key;
  }
  std::string_view operator()(std::string_view key) const {
    return key;
  }
};

// Bounded top-K selection over a scanned range: only the K closest
// candidates are ever stored, however wide the prefix range is, so
// a one-letter prefix over a huge dictionary costs a scan, not a
// collect-all allocation (or, for the pack, a string copy per
// match). View extracts the ranking key from a stored candidate.
template <typename T, typename View> class BoundedTopK {
public:
  BoundedTopK(std::size_t limit, View view) : limit_(ClampTopK(limit)), view_(view) {
    heap_.reserve(limit_);
  }

  void Offer(T candidate) {
    if (limit_ == 0) {
      return;
    }
    const auto closer = [this](const T &left, const T &right) {
      return CloserFirst(view_(left), view_(right));
    };
    if (heap_.size() < limit_) {
      heap_.push_back(std::move(candidate));
      std::push_heap(heap_.begin(), heap_.end(), closer);
    } else if (CloserFirst(view_(candidate), view_(heap_.front()))) {
      std::pop_heap(heap_.begin(), heap_.end(), closer);
      heap_.back() = std::move(candidate);
      std::push_heap(heap_.begin(), heap_.end(), closer);
    }
  }

  std::vector<T> Finish() {
    std::ranges::sort(heap_, [this](const T &left, const T &right) {
      return CloserFirst(view_(left), view_(right));
    });
    return std::move(heap_);
  }

private:
  std::size_t limit_;
  View view_;
  std::vector<T> heap_; // worst kept candidate on top
};

// A read head over the JSON text. Every parse step either consumes exactly
// what it recognises or reports failure without the caller having to reason
// about partial progress: a failed load is discarded wholesale.
struct Cursor {
  std::string_view text;
  std::size_t at = 0;

  [[nodiscard]] bool Done() const {
    return at >= text.size();
  }

  [[nodiscard]] std::optional<char> Peek() const {
    if (Done()) {
      return std::nullopt;
    }
    return text[at];
  }

  bool Eat(char expected) {
    if (Peek() != expected) {
      return false;
    }
    ++at;
    return true;
  }

  // JSON allows exactly these four blank characters between tokens.
  void SkipBlanks() {
    while (!Done()) {
      const char ch = text[at];
      if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
        return;
      }
      ++at;
    }
  }
};

std::optional<std::uint32_t> HexDigit(char ch) {
  if (ch >= '0' && ch <= '9') {
    return static_cast<std::uint32_t>(ch - '0');
  }
  if (ch >= 'a' && ch <= 'f') {
    return static_cast<std::uint32_t>(ch - 'a') + 10U;
  }
  if (ch >= 'A' && ch <= 'F') {
    return static_cast<std::uint32_t>(ch - 'A') + 10U;
  }
  return std::nullopt;
}

// Reads the four hex digits that follow a \u escape introducer.
std::optional<std::uint32_t> ReadHexQuad(Cursor &cursor) {
  if (cursor.text.size() - cursor.at < 4) {
    return std::nullopt;
  }
  std::uint32_t value = 0;
  for (int digit = 0; digit < 4; ++digit) {
    const std::optional<std::uint32_t> nibble = HexDigit(cursor.text[cursor.at]);
    if (!nibble.has_value()) {
      return std::nullopt;
    }
    value = (value << 4U) | *nibble;
    ++cursor.at;
  }
  return value;
}

void AppendUtf8(std::string &out, char32_t codePoint) {
  const auto bits = static_cast<std::uint32_t>(codePoint);
  if (bits < 0x80U) {
    out.push_back(static_cast<char>(bits));
    return;
  }
  // Continuation bytes are filled from the least significant end, so the
  // lead byte is the only one that depends on the encoded length.
  std::array<char, 3> tail{};
  int tailLength = 0;
  std::uint32_t rest = bits;
  // Each extra continuation byte leaves fewer bits for the lead byte:
  // five, then four, then three. Keep peeling while the remainder is
  // too wide for the lead byte that the current length would use.
  constexpr std::array<std::uint32_t, 3> kLeadCapacity = {0x80U, 0x20U, 0x10U};
  while (tailLength < 3 && rest >= kLeadCapacity[tailLength]) {
    tail[tailLength++] = static_cast<char>(0x80U | (rest & 0x3FU));
    rest >>= 6U;
  }
  constexpr std::array<std::uint32_t, 4> kLeadMarks = {0U, 0xC0U, 0xE0U, 0xF0U};
  out.push_back(static_cast<char>(kLeadMarks[tailLength] | rest));
  while (tailLength > 0) {
    out.push_back(tail[--tailLength]);
  }
}

// Resolves one \uXXXX escape, joining a surrogate pair when present. A
// surrogate that stands alone, in either half, is malformed JSON for our
// purposes and fails the whole load.
std::optional<char32_t> ReadUnicodeEscape(Cursor &cursor) {
  const std::optional<std::uint32_t> first = ReadHexQuad(cursor);
  if (!first.has_value()) {
    return std::nullopt;
  }
  if (*first < 0xD800U || *first > 0xDFFFU) {
    return static_cast<char32_t>(*first);
  }
  if (*first > 0xDBFFU) {
    return std::nullopt; // A low surrogate with no high half before it.
  }
  if (!cursor.Eat('\\') || !cursor.Eat('u')) {
    return std::nullopt;
  }
  const std::optional<std::uint32_t> second = ReadHexQuad(cursor);
  if (!second.has_value() || *second < 0xDC00U || *second > 0xDFFFU) {
    return std::nullopt;
  }
  const std::uint32_t joined = 0x10000U + (((*first - 0xD800U) << 10U) | (*second - 0xDC00U));
  return static_cast<char32_t>(joined);
}

std::optional<char> SimpleEscape(char code) {
  switch (code) {
  case '"':
    return '"';
  case '\\':
    return '\\';
  case '/':
    return '/';
  case 'b':
    return '\b';
  case 'f':
    return '\f';
  case 'n':
    return '\n';
  case 'r':
    return '\r';
  case 't':
    return '\t';
  default:
    return std::nullopt;
  }
}

// Reads one JSON string. Plain runs are copied in bulk; a raw control
// character, an unknown escape, or the end of the text before the closing
// quote all fail. Bytes outside ASCII pass through untouched, so text that
// is already UTF-8 (Bengali rules included) needs no special handling.
std::optional<std::string> ReadString(Cursor &cursor) {
  if (!cursor.Eat('"')) {
    return std::nullopt;
  }
  std::string decoded;
  while (true) {
    const std::size_t runStart = cursor.at;
    while (!cursor.Done()) {
      const auto byte = static_cast<unsigned char>(cursor.text[cursor.at]);
      if (byte == '"' || byte == '\\' || byte < 0x20U) {
        break;
      }
      ++cursor.at;
    }
    decoded.append(cursor.text.substr(runStart, cursor.at - runStart));
    if (cursor.Done()) {
      return std::nullopt;
    }
    const char stop = cursor.text[cursor.at++];
    if (stop == '"') {
      return decoded;
    }
    if (stop != '\\' || cursor.Done()) {
      return std::nullopt; // A raw control character, or a dangling escape.
    }
    const char code = cursor.text[cursor.at++];
    if (code == 'u') {
      const std::optional<char32_t> codePoint = ReadUnicodeEscape(cursor);
      if (!codePoint.has_value()) {
        return std::nullopt;
      }
      AppendUtf8(decoded, *codePoint);
      continue;
    }
    const std::optional<char> escaped = SimpleEscape(code);
    if (!escaped.has_value()) {
      return std::nullopt;
    }
    decoded.push_back(*escaped);
  }
}

using RuleTable = std::unordered_map<std::string, std::string>;

// Parses the complete document: one object, string keys, string values,
// and nothing after the closing brace but blanks. Commas only ever sit
// between two entries, which rules out leading, doubled, and trailing
// commas without needing a special case for any of them.
std::optional<RuleTable> ParseRuleObject(std::string_view document) {
  if (document.size() > kMaxTextBytes) {
    return std::nullopt;
  }
  Cursor cursor{.text = document};
  cursor.SkipBlanks();
  if (!cursor.Eat('{')) {
    return std::nullopt;
  }
  RuleTable rules;
  std::size_t pairs = 0;
  cursor.SkipBlanks();
  if (!cursor.Eat('}')) {
    while (true) {
      if (++pairs > kMaxDictionaryEntries) {
        return std::nullopt;
      }
      std::optional<std::string> key = ReadString(cursor);
      if (!key.has_value()) {
        return std::nullopt;
      }
      cursor.SkipBlanks();
      if (!cursor.Eat(':')) {
        return std::nullopt;
      }
      cursor.SkipBlanks();
      std::optional<std::string> value = ReadString(cursor);
      if (!value.has_value()) {
        return std::nullopt;
      }
      // A repeated key keeps its newest value: older releases appended
      // custom-rule overrides to the file instead of rewriting it.
      rules.insert_or_assign(std::move(*key), std::move(*value));
      cursor.SkipBlanks();
      if (cursor.Eat('}')) {
        break;
      }
      if (!cursor.Eat(',')) {
        return std::nullopt;
      }
      cursor.SkipBlanks();
    }
  }
  cursor.SkipBlanks();
  if (!cursor.Done()) {
    return std::nullopt;
  }
  return rules;
}

// The sorted key list that backs prefix completion, built from a rule
// table before the table is swapped in so the two never disagree.
std::vector<std::string> SortedKeysOf(const RuleTable &rules) {
  std::vector<std::string> keys;
  keys.reserve(rules.size());
  for (const auto &rule : rules) {
    keys.push_back(rule.first);
  }
  std::ranges::sort(keys);
  return keys;
}

} // namespace

bool AutoCorrectDictionary::LoadFromFile(const std::string &path) {
  // Open and map exactly once. MappedFile checks regular-file type
  // and the byte cap on the opened handle itself, so there is no
  // stat-then-reopen window in which the path could be swapped for
  // a FIFO (blocking a peek/read), a device, or an oversized file,
  // and the magic check, the binary loaders and the text parsers
  // all see the same bytes. Symlinks to a regular file are fine
  // (the open follows them).
  const MappedFile mapped = MappedFile::Open(path, kMaxBinaryBytes);
  if (!mapped.IsOpen()) {
    return false;
  }
  const std::span<const std::byte> bytes = mapped.Bytes();
  const std::string_view document(reinterpret_cast<const char *>(bytes.data()), bytes.size());
  // Identify a binary dictionary by its magic header, never by
  // extension alone: .sbd is also used by unrelated software
  // (Thunderbird mail folders, SeqBuilder, Superbase), and a
  // renamed Suborno image must still load while a foreign or
  // corrupt .sbd file must be refused. The binary loaders then
  // re-check the byte cap and validate version, section arithmetic
  // and checksum before any lookup.
  if (document.starts_with("SBDT0001")) {
    // Zero-copy: answer lookups straight from the mapping.
    return LoadFromSbd(bytes, mapped.Owner());
  }
  if (document.starts_with("SUBAC001")) {
    return LoadFromPackBytes(document);
  }
  if (path.ends_with(".sbd") || path.ends_with(".pack")) {
    // Claims to be a binary dictionary but carries no Suborno
    // magic: refuse it instead of parsing it as text.
    return false;
  }
  if (document.size() > kMaxTextBytes) {
    return false;
  }
  if (path.ends_with(".tsv")) {
    return LoadFromTsvString(document);
  }
  return LoadFromJsonString(document);
}

bool AutoCorrectDictionary::LoadFromJsonString(std::string_view jsonContent) {
  std::optional<RuleTable> parsed = ParseRuleObject(jsonContent);
  if (!parsed.has_value()) {
    return false;
  }
  std::vector<std::string> keys = SortedKeysOf(*parsed);
  const std::unique_lock lock(gate_);
  table_ = std::move(*parsed);
  keyIndex_ = std::move(keys);
  packBytes_.clear();
  packEntryCount_ = 0;
  ClearSbdLocked();
  ready_ = true;
  return true;
}

void AutoCorrectDictionary::Clear() {
  const std::unique_lock lock(gate_);
  table_.clear();
  keyIndex_.clear();
  packBytes_.clear();
  packEntryCount_ = 0;
  ClearSbdLocked();
  ready_ = false;
}

bool AutoCorrectDictionary::Lookup(std::string_view key, std::string &output) const {
  const std::shared_lock lock(gate_);
  if (!sbdBytes_.empty()) {
    return SbdLookup(key, output);
  }
  if (!packBytes_.empty()) {
    return PackLookup(key, output);
  }
  const auto found = table_.find(std::string(key));
  if (found == table_.end()) {
    return false;
  }
  output = found->second;
  return true;
}

bool AutoCorrectDictionary::ResolveAutoCorrect(std::string_view input, std::string &output,
                                               bool enabled) const {
  if (enabled) {
    std::string replacement;
    if (Lookup(input, replacement)) {
      const bool literal = replacement == input;
      output = std::move(replacement);
      return literal;
    }
  }
  output.assign(input);
  return false;
}

void AutoCorrectDictionary::SetEntry(std::string key, std::string value) {
  // Growth cap, checked before any materialisation so a refused
  // insert leaves the current storage mode (table, pack or .sbd
  // view) and every rule exactly as they were: a field wider than
  // the .sbd u16 length could never be persisted, and a new key
  // past the loader entry cap would build a dictionary no loader
  // accepts. Replacing an existing key is always allowed.
  if (key.size() > kMaxSbdFieldBytes || value.size() > kMaxSbdFieldBytes) {
    return;
  }
  const std::unique_lock lock(gate_);
  std::size_t currentSize = table_.size();
  bool exists = table_.contains(key);
  if (!sbdBytes_.empty()) {
    currentSize = sbdEntryCount_;
    std::string existing;
    exists = SbdLookup(key, existing);
  } else if (!packBytes_.empty()) {
    currentSize = packEntryCount_;
    std::string existing;
    exists = PackLookup(key, existing);
  }
  if (!exists && currentSize >= kMaxDictionaryEntries) {
    return;
  }
  if (!sbdBytes_.empty()) {
    table_ = SbdSnapshot();
    keyIndex_ = SortedKeysOf(table_);
    ClearSbdLocked();
  }
  if (!packBytes_.empty()) {
    table_ = PackSnapshot();
    keyIndex_ = SortedKeysOf(table_);
    packBytes_.clear();
    packEntryCount_ = 0;
  }
  if (!table_.contains(key)) {
    const auto slot = std::ranges::lower_bound(keyIndex_, key);
    keyIndex_.insert(slot, key);
  }
  table_.insert_or_assign(std::move(key), std::move(value));
  ready_ = true;
}

std::vector<std::string> AutoCorrectDictionary::FindKeysWithPrefix(std::string_view prefix,
                                                                   std::size_t maxResults) const {
  std::vector<std::string> matches;
  maxResults = ClampTopK(maxResults);
  if (prefix.empty() || maxResults == 0) {
    return matches;
  }
  const std::shared_lock lock(gate_);
  if (!sbdBytes_.empty()) {
    return SbdKeysWithPrefix(prefix, maxResults);
  }
  if (!packBytes_.empty()) {
    return PackKeysWithPrefix(prefix, maxResults);
  }
  // Every key carrying this prefix sits in one unbroken stretch of the
  // sorted index. Rank pointers into that stretch with a bounded
  // top-K selection and copy only the winners, so a wide prefix
  // neither allocates a string nor a pointer per match.
  BoundedTopK<const std::string *, KeyView> ranked(maxResults, KeyView{});
  auto at = std::ranges::lower_bound(keyIndex_, prefix, {},
                                     [](const std::string &key) { return std::string_view(key); });
  for (; at != keyIndex_.end() && at->starts_with(prefix); ++at) {
    if (at->size() > prefix.size()) {
      ranked.Offer(&*at);
    }
  }
  const std::vector<const std::string *> winners = ranked.Finish();
  matches.reserve(winners.size());
  for (const std::string *key : winners) {
    matches.push_back(*key);
  }
  return matches;
}

std::unordered_map<std::string, std::string> AutoCorrectDictionary::SnapshotEntries() const {
  const std::shared_lock lock(gate_);
  if (!sbdBytes_.empty()) {
    return SbdSnapshot();
  }
  if (!packBytes_.empty()) {
    return PackSnapshot();
  }
  return table_;
}

std::size_t AutoCorrectDictionary::Size() const {
  const std::shared_lock lock(gate_);
  if (!sbdBytes_.empty()) {
    return sbdEntryCount_;
  }
  return packBytes_.empty() ? table_.size() : packEntryCount_;
}

bool AutoCorrectDictionary::IsLoaded() const {
  const std::shared_lock lock(gate_);
  return ready_;
}

// ---- SUBAC001 binary pack -------------------------------------------------
// Layout: 64-byte header, double-array nodes (base/check i32 pairs),
// terminals (node, entry index) sorted by node, entries (key pool index,
// value pool index) sorted by key, front-coded pool block offsets, the
// pool bytes, and an 8-byte FNV-1a checksum trailer. All integers are
// little-endian. The suggestion lexicon pack (SUBDAT1) uses the same
// double-array + front-coded pool design; this is its auto-correct twin.
namespace {

constexpr std::string_view kAcPackMagic = "SUBAC001";
constexpr std::size_t kAcPackHeaderBytes = 64;
constexpr std::size_t kAcPoolBlockSize = 16;

void AppendU32(std::string &out, std::uint32_t value) {
  for (unsigned int i = 0; i < 4U; ++i) {
    out.push_back(static_cast<char>((value >> (8U * i)) & 0xffU));
  }
}

void AppendI32(std::string &out, std::int32_t value) {
  AppendU32(out, static_cast<std::uint32_t>(value));
}

void AppendVarint(std::string &out, std::size_t value) {
  while (value >= 0x80U) {
    out.push_back(static_cast<char>((value & 0x7fU) | 0x80U));
    value >>= 7U;
  }
  out.push_back(static_cast<char>(value));
}

std::uint32_t ReadU32(std::string_view bytes, std::size_t offset) {
  std::uint32_t value = 0;
  for (unsigned int i = 0; i < 4U; ++i) {
    value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + i])) << (8U * i);
  }
  return value;
}

std::int32_t ReadI32(std::string_view bytes, std::size_t offset) {
  return static_cast<std::int32_t>(ReadU32(bytes, offset));
}

bool ReadVarint(std::string_view bytes, std::size_t limit, std::size_t &offset,
                std::size_t &value) {
  value = 0;
  unsigned int shift = 0;
  while (offset < limit) {
    const auto byte = static_cast<unsigned char>(bytes[offset++]);
    const std::size_t bits = byte & 0x7fU;
    // A crafted varint must not shift past the value width (undefined
    // on 32-bit size_t) or drop high bits into a plausible length.
    if (shift >= sizeof(std::size_t) * 8U ||
        bits > (std::numeric_limits<std::size_t>::max() >> shift)) {
      return false;
    }
    value |= bits << shift;
    if ((byte & 0x80U) == 0) {
      return true;
    }
    shift += 7U;
  }
  return false;
}

std::uint64_t AcPackChecksum(std::string_view bytes) {
  std::uint64_t hash = 1469598103934665603ULL;
  for (const char ch : bytes) {
    hash ^= static_cast<unsigned char>(ch);
    hash *= 1099511628211ULL;
  }
  return hash;
}

struct AcPackView {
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

// Proves every structure the pack readers trust, so a pack with a
// valid checksum but crafted contents is rejected at load instead of
// reading out of bounds at lookup: terminal nodes are sorted, inside
// the double array and name each entry exactly once, entry pool
// indices exist, parent links match the transitions that reach them,
// and the front-coded pool decodes exactly to the end of the body
// with block offsets at the block starts.
bool ValidAcPackBody(std::string_view pack, const AcPackView &view) {
  if (view.nodeCount == 0 || (view.entryCount == 0) != (view.poolCount == 0)) {
    return false;
  }
  const auto baseAt = [&](std::uint32_t node) {
    return ReadI32(pack, view.nodesOffset + (static_cast<std::size_t>(node) * 8));
  };
  const auto checkAt = [&](std::uint32_t node) {
    return ReadI32(pack, view.nodesOffset + (static_cast<std::size_t>(node) * 8) + 4);
  };
  if (checkAt(0) != -2 || baseAt(0) < 0) {
    return false;
  }
  for (std::uint32_t node = 1; node < view.nodeCount; ++node) {
    const std::int32_t parent = checkAt(node);
    if (parent == -1) {
      if (baseAt(node) != 0) {
        return false; // unoccupied slots carry no transitions
      }
      continue;
    }
    if (parent < 0 || std::cmp_greater_equal(parent, view.nodeCount) || baseAt(node) < 0 ||
        (parent != 0 && checkAt(static_cast<std::uint32_t>(parent)) == -1)) {
      return false;
    }
    const std::int32_t parentBase = baseAt(static_cast<std::uint32_t>(parent));
    const std::int64_t code = static_cast<std::int64_t>(node) - parentBase;
    if (parentBase <= 0 || code < 1 || code > 256) {
      return false; // the parent must actually transition to this node
    }
  }
  std::vector<bool> entrySeen(view.entryCount, false);
  std::uint32_t previousNode = 0;
  for (std::uint32_t i = 0; i < view.terminalCount; ++i) {
    const std::uint32_t node =
        ReadU32(pack, view.terminalsOffset + (static_cast<std::size_t>(i) * 8));
    const std::uint32_t entry =
        ReadU32(pack, view.terminalsOffset + (static_cast<std::size_t>(i) * 8) + 4);
    if (node >= view.nodeCount || (node != 0 && checkAt(node) == -1) ||
        (i > 0 && node <= previousNode) || entry >= view.entryCount || entrySeen[entry]) {
      return false;
    }
    entrySeen[entry] = true;
    previousNode = node;
  }
  for (std::uint32_t i = 0; i < view.entryCount; ++i) {
    const std::size_t at = view.entriesOffset + (static_cast<std::size_t>(i) * 8);
    if (ReadU32(pack, at) >= view.poolCount || ReadU32(pack, at + 4) >= view.poolCount) {
      return false;
    }
  }
  std::size_t offset = view.poolOffset;
  std::size_t previousSize = 0;
  for (std::uint32_t i = 0; i < view.poolCount; ++i) {
    if (i % kAcPoolBlockSize == 0) {
      if (ReadU32(pack, view.poolBlocksOffset + ((i / kAcPoolBlockSize) * 4ULL)) !=
          offset - view.poolOffset) {
        return false;
      }
      previousSize = 0;
    }
    std::size_t shared = 0;
    std::size_t suffix = 0;
    if (!ReadVarint(pack, view.bodySize, offset, shared) ||
        !ReadVarint(pack, view.bodySize, offset, suffix) || shared > previousSize ||
        (i % kAcPoolBlockSize == 0 && shared != 0) || suffix > view.bodySize - offset) {
      return false;
    }
    offset += suffix;
    previousSize = shared + suffix;
  }
  return offset == view.bodySize;
}

// Validates magic, version, section arithmetic and checksum. Every
// offset the readers later trust is proven inside the body here.
std::optional<AcPackView> ParseAcPack(std::string_view pack) {
  if (pack.size() < kAcPackHeaderBytes + 8 || pack.size() > kMaxBinaryBytes ||
      !pack.starts_with(kAcPackMagic)) {
    return std::nullopt;
  }
  AcPackView view;
  view.bodySize = pack.size() - 8;
  view.entryCount = ReadU32(pack, 12);
  view.nodeCount = ReadU32(pack, 16);
  view.poolCount = ReadU32(pack, 20);
  view.terminalCount = ReadU32(pack, 24);
  view.nodesOffset = ReadU32(pack, 28);
  view.terminalsOffset = ReadU32(pack, 32);
  view.entriesOffset = ReadU32(pack, 36);
  view.poolBlocksOffset = ReadU32(pack, 40);
  view.poolOffset = ReadU32(pack, 44);
  const std::size_t blockCount = (view.poolCount + kAcPoolBlockSize - 1) / kAcPoolBlockSize;
  // Header caps and section arithmetic before the checksum scan: a
  // crafted header is refused without walking a body it cannot
  // legitimately describe.
  if (ReadU32(pack, 8) != 1 || view.entryCount > kMaxDictionaryEntries ||
      view.terminalCount != view.entryCount || view.nodesOffset != kAcPackHeaderBytes ||
      view.terminalsOffset != view.nodesOffset + (view.nodeCount * 8ULL) ||
      view.entriesOffset != view.terminalsOffset + (view.terminalCount * 8ULL) ||
      view.poolBlocksOffset != view.entriesOffset + (view.entryCount * 8ULL) ||
      view.poolOffset != view.poolBlocksOffset + (blockCount * 4ULL) ||
      view.poolOffset > view.bodySize) {
    return std::nullopt;
  }
  std::uint64_t stored = 0;
  for (unsigned int i = 0; i < 8U; ++i) {
    stored |= static_cast<std::uint64_t>(
                  static_cast<unsigned char>(pack[pack.size() - 8 + static_cast<std::size_t>(i)]))
              << (8U * i);
  }
  if (stored != AcPackChecksum(pack.substr(0, pack.size() - 8)) || !ValidAcPackBody(pack, view)) {
    return std::nullopt;
  }
  return view;
}

std::string AcPoolString(std::string_view pack, const AcPackView &view, std::uint32_t poolIndex) {
  if (poolIndex >= view.poolCount) {
    return {};
  }
  const std::size_t block = poolIndex / kAcPoolBlockSize;
  std::size_t offset = view.poolOffset + ReadU32(pack, view.poolBlocksOffset + (block * 4));
  std::string current;
  for (std::size_t i = block * kAcPoolBlockSize; i <= poolIndex; ++i) {
    std::size_t shared = 0;
    std::size_t suffix = 0;
    if (offset > view.bodySize || !ReadVarint(pack, view.bodySize, offset, shared) ||
        !ReadVarint(pack, view.bodySize, offset, suffix) || shared > current.size() ||
        suffix > view.bodySize - offset) {
      return {};
    }
    current.resize(shared);
    current.append(pack.substr(offset, suffix));
    offset += suffix;
  }
  return current;
}

// Double-array walk over raw key bytes (code = byte + 1, so every byte
// value is a legal edge). Returns the node index or -1.
std::int64_t AcWalk(std::string_view pack, const AcPackView &view, std::string_view key) {
  std::int64_t node = 0;
  for (const char ch : key) {
    const std::int32_t base =
        ReadI32(pack, view.nodesOffset + (static_cast<std::size_t>(node) * 8));
    if (base <= 0) {
      return -1;
    }
    const std::int64_t child = static_cast<std::int64_t>(base) + static_cast<unsigned char>(ch) + 1;
    if (child < 0 || std::cmp_greater_equal(child, view.nodeCount) ||
        ReadI32(pack, view.nodesOffset + (static_cast<std::size_t>(child) * 8) + 4) != node) {
      return -1;
    }
    node = child;
  }
  return node;
}

// Entry index for a terminal node, or -1. Terminals are sorted by node.
std::int64_t AcTerminalEntry(std::string_view pack, const AcPackView &view, std::int64_t node) {
  std::size_t low = 0;
  std::size_t high = view.terminalCount;
  while (low < high) {
    const std::size_t mid = low + ((high - low) / 2);
    const std::uint32_t at = ReadU32(pack, view.terminalsOffset + (mid * 8));
    if (std::cmp_less(at, node)) {
      low = mid + 1;
    } else if (std::cmp_greater(at, node)) {
      high = mid;
    } else {
      return ReadU32(pack, view.terminalsOffset + (mid * 8) + 4);
    }
  }
  return -1;
}

// The one TSV grammar, shared with dictc (tools/dictc/main.cpp):
// '#' comment lines, then key<TAB>value[<TAB>weight[<TAB>flags]]
// with weight an integer 0-1000 and flags "literal" (key == value)
// or "0". Weight and flags are validated here even though the rule
// table keeps only key and value, so a document dictc accepts can
// never fail the runtime loader, and a malformed one fails both.
// Strict UTF-8 with no control characters: a rule key or value is
// printable text (Bengali included). Invalid bytes would otherwise
// compile into the .sbd pool and surface as mojibake at typing time,
// so both parsers refuse them at load/build time instead.
bool ValidTsvText(std::string_view text) {
  std::size_t at = 0;
  while (at < text.size()) {
    const auto first = static_cast<unsigned char>(text[at]);
    std::size_t length = 0;
    std::uint32_t codePoint = 0;
    if (first < 0x80U) {
      length = 1;
      codePoint = first;
    } else if ((first & 0xE0U) == 0xC0U) {
      length = 2;
      codePoint = first & 0x1FU;
    } else if ((first & 0xF0U) == 0xE0U) {
      length = 3;
      codePoint = first & 0x0FU;
    } else if ((first & 0xF8U) == 0xF0U) {
      length = 4;
      codePoint = first & 0x07U;
    } else {
      return false;
    }
    if (at + length > text.size()) {
      return false;
    }
    for (std::size_t i = 1; i < length; ++i) {
      const auto next = static_cast<unsigned char>(text[at + i]);
      if ((next & 0xC0U) != 0x80U) {
        return false;
      }
      codePoint = (codePoint << 6U) | (next & 0x3FU);
    }
    std::uint32_t minimum = 0x10000U;
    if (length == 2) {
      minimum = 0x80U;
    } else if (length == 3) {
      minimum = 0x800U;
    }
    if ((length > 1 && codePoint < minimum) || codePoint > 0x10FFFFU ||
        (codePoint >= 0xD800U && codePoint <= 0xDFFFU) || codePoint < 0x20U || codePoint == 0x7FU) {
      return false;
    }
    at += length;
  }
  return true;
}

bool ValidTsvWeight(std::string_view text) {
  if (text.empty() || text.size() > 4) {
    return false;
  }
  int weight = 0;
  for (const char ch : text) {
    if (ch < '0' || ch > '9') {
      return false;
    }
    weight = (weight * 10) + (ch - '0');
  }
  return weight <= 1000;
}

std::optional<RuleTable> ParseRuleTsv(std::string_view document) {
  if (document.size() > kMaxTextBytes) {
    return std::nullopt;
  }
  // A UTF-8 BOM (Windows editors add one) is not part of the first
  // key; without this the first rule silently never matches.
  if (document.starts_with("\xEF\xBB\xBF")) {
    document.remove_prefix(3);
  }
  RuleTable rules;
  std::size_t rows = 0;
  std::size_t at = 0;
  while (at < document.size()) {
    const std::size_t newline = document.find('\n', at);
    std::string_view line = document.substr(
        at, newline == std::string_view::npos ? std::string_view::npos : newline - at);
    at = newline == std::string_view::npos ? document.size() : newline + 1;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (line.empty() || line.front() == '#') {
      continue;
    }
    if (++rows > kMaxDictionaryEntries) {
      return std::nullopt;
    }
    std::array<std::string_view, 4> fields{};
    std::size_t fieldCount = 0;
    std::size_t fieldAt = 0;
    while (true) {
      if (fieldCount == 4) {
        return std::nullopt;
      }
      const std::size_t tab = line.find('\t', fieldAt);
      fields[fieldCount++] =
          line.substr(fieldAt, tab == std::string_view::npos ? tab : tab - fieldAt);
      if (tab == std::string_view::npos) {
        break;
      }
      fieldAt = tab + 1;
    }
    // Same bounds dictc enforces: key 1-64 bytes, value fits the
    // .sbd u16 length, both printable UTF-8. Anything wider would
    // be silently dropped or corrupted by the binary form.
    if (fieldCount < 2 || fields[0].empty() || fields[0].size() > 64 || fields[1].empty() ||
        fields[1].size() > 0xffffU || !ValidTsvText(fields[0]) || !ValidTsvText(fields[1])) {
      return std::nullopt;
    }
    if (fieldCount >= 3 && !ValidTsvWeight(fields[2])) {
      return std::nullopt;
    }
    if (fieldCount == 4 && fields[3] != "0" &&
        !(fields[3] == "literal" && fields[0] == fields[1])) {
      return std::nullopt;
    }
    rules.insert_or_assign(std::string(fields[0]), std::string(fields[1]));
  }
  if (rules.empty()) {
    return std::nullopt;
  }
  return rules;
}

} // namespace

std::string
AutoCorrectDictionary::BuildPack(const std::unordered_map<std::string, std::string> &entries) {
  // Refuse to emit an image the loader would reject: past the entry
  // cap here, past the byte cap at each growth point below and in
  // the final size check. An empty return is the refusal signal;
  // callers verify by loading the image before persisting it.
  if (entries.size() > kMaxDictionaryEntries) {
    return {};
  }
  // Views into the caller's table (alive and unmodified for the
  // whole build) instead of string copies, so building cannot
  // amplify a large input table several times over.
  std::vector<const std::pair<const std::string, std::string> *> sorted;
  sorted.reserve(entries.size());
  for (const auto &entry : entries) {
    sorted.push_back(&entry);
  }
  std::ranges::sort(sorted,
                    [](const auto *left, const auto *right) { return left->first < right->first; });

  std::vector<std::string_view> pool;
  pool.reserve(sorted.size() * 2);
  for (const auto *entry : sorted) {
    pool.push_back(entry->first);
    pool.push_back(entry->second);
  }
  std::ranges::sort(pool);
  const auto duplicateTail = std::ranges::unique(pool);
  pool.erase(duplicateTail.begin(), duplicateTail.end());
  std::unordered_map<std::string_view, std::uint32_t> poolIndex;
  poolIndex.reserve(pool.size());
  for (std::size_t i = 0; i < pool.size(); ++i) {
    poolIndex.emplace(pool[i], static_cast<std::uint32_t>(i));
  }
  std::string poolBytes;
  std::vector<std::uint32_t> poolBlocks;
  for (std::size_t i = 0; i < pool.size(); ++i) {
    if (i % kAcPoolBlockSize == 0) {
      poolBlocks.push_back(static_cast<std::uint32_t>(poolBytes.size()));
    }
    std::size_t shared = 0;
    if (i % kAcPoolBlockSize != 0) {
      const std::string_view previous = pool[i - 1];
      while (shared < previous.size() && shared < pool[i].size() &&
             previous[shared] == pool[i][shared]) {
        ++shared;
      }
    }
    AppendVarint(poolBytes, shared);
    AppendVarint(poolBytes, pool[i].size() - shared);
    poolBytes.append(pool[i].substr(shared));
    if (poolBytes.size() > kMaxBinaryBytes) {
      return {}; // the pool alone busts the image cap
    }
  }

  struct BuildNode {
    std::vector<std::pair<int, int>> children; // code, node index
    std::int64_t entryIndex = -1;
  };
  std::vector<BuildNode> trie(1);
  for (std::size_t i = 0; i < sorted.size(); ++i) {
    int node = 0;
    for (const char ch : sorted[i]->first) {
      const int code = static_cast<unsigned char>(ch) + 1;
      int next = -1;
      for (const auto &[childCode, childNode] : trie[static_cast<std::size_t>(node)].children) {
        if (childCode == code) {
          next = childNode;
          break;
        }
      }
      if (next < 0) {
        // Every trie node occupies a distinct double-array slot at
        // 8 bytes in the image; past cap/8 nodes the image cannot
        // fit however small the pool is.
        if (trie.size() > kMaxBinaryBytes / 8) {
          return {};
        }
        next = static_cast<int>(trie.size());
        trie[static_cast<std::size_t>(node)].children.emplace_back(code, next);
        trie.emplace_back();
      }
      node = next;
    }
    trie[static_cast<std::size_t>(node)].entryIndex = static_cast<std::int64_t>(i);
  }

  std::vector<std::int32_t> base(trie.size() + 256, 0);
  std::vector<std::int32_t> check(trie.size() + 256, -1);
  std::vector<int> daIndex(trie.size(), -1);
  daIndex[0] = 0;
  check[0] = -2;
  std::vector<int> queue{0};
  std::size_t hint = 1;
  for (std::size_t head = 0; head < queue.size(); ++head) {
    const int node = queue[head];
    const auto &children = trie[static_cast<std::size_t>(node)].children;
    if (children.empty()) {
      continue;
    }
    std::size_t candidate = hint;
    while (true) {
      bool fits = true;
      for (const auto &[code, child] : children) {
        (void)child;
        const std::size_t slot = candidate + static_cast<std::size_t>(code);
        if (slot > kMaxBinaryBytes / 8) {
          return {}; // sparse placement busts the image cap
        }
        if (slot >= check.size()) {
          base.resize(slot + 256, 0);
          check.resize(slot + 256, -1);
        }
        if (check[slot] != -1) {
          fits = false;
          break;
        }
      }
      if (fits) {
        break;
      }
      ++candidate;
    }
    hint = candidate;
    base[static_cast<std::size_t>(daIndex[static_cast<std::size_t>(node)])] =
        static_cast<std::int32_t>(candidate);
    for (const auto &[code, child] : children) {
      const std::size_t slot = candidate + static_cast<std::size_t>(code);
      check[slot] = daIndex[static_cast<std::size_t>(node)];
      daIndex[static_cast<std::size_t>(child)] = static_cast<int>(slot);
      queue.push_back(child);
    }
  }
  std::size_t nodeCount = check.size();
  while (nodeCount > 0 && check[nodeCount - 1] == -1) {
    --nodeCount;
  }

  std::vector<std::pair<std::uint32_t, std::uint32_t>> terminals;
  for (std::size_t i = 0; i < trie.size(); ++i) {
    if (trie[i].entryIndex >= 0) {
      terminals.emplace_back(static_cast<std::uint32_t>(daIndex[i]),
                             static_cast<std::uint32_t>(trie[i].entryIndex));
    }
  }
  std::ranges::sort(terminals);

  const std::size_t nodesOffset = kAcPackHeaderBytes;
  const std::size_t terminalsOffset = nodesOffset + (nodeCount * 8);
  const std::size_t entriesOffset = terminalsOffset + (terminals.size() * 8);
  const std::size_t poolBlocksOffset = entriesOffset + (sorted.size() * 8);
  const std::size_t poolOffset = poolBlocksOffset + (poolBlocks.size() * 4);
  if (poolOffset + poolBytes.size() + 8 > kMaxBinaryBytes) {
    return {};
  }

  std::string out(kAcPackMagic);
  AppendU32(out, 1); // version
  AppendU32(out, static_cast<std::uint32_t>(sorted.size()));
  AppendU32(out, static_cast<std::uint32_t>(nodeCount));
  AppendU32(out, static_cast<std::uint32_t>(pool.size()));
  AppendU32(out, static_cast<std::uint32_t>(terminals.size()));
  AppendU32(out, static_cast<std::uint32_t>(nodesOffset));
  AppendU32(out, static_cast<std::uint32_t>(terminalsOffset));
  AppendU32(out, static_cast<std::uint32_t>(entriesOffset));
  AppendU32(out, static_cast<std::uint32_t>(poolBlocksOffset));
  AppendU32(out, static_cast<std::uint32_t>(poolOffset));
  out.resize(kAcPackHeaderBytes, '\0');
  for (std::size_t i = 0; i < nodeCount; ++i) {
    AppendI32(out, base[i]);
    AppendI32(out, check[i]);
  }
  for (const auto &[node, entry] : terminals) {
    AppendU32(out, node);
    AppendU32(out, entry);
  }
  for (const auto *entry : sorted) {
    AppendU32(out, poolIndex.at(entry->first));
    AppendU32(out, poolIndex.at(entry->second));
  }
  for (const std::uint32_t block : poolBlocks) {
    AppendU32(out, block);
  }
  out.append(poolBytes);
  const std::uint64_t checksum = AcPackChecksum(out);
  for (unsigned int i = 0; i < 8U; ++i) {
    out.push_back(static_cast<char>((checksum >> (8U * i)) & 0xffU));
  }
  return out;
}

bool AutoCorrectDictionary::LoadFromTsvString(std::string_view tsvContent) {
  std::optional<RuleTable> parsed = ParseRuleTsv(tsvContent);
  if (!parsed.has_value()) {
    return false;
  }
  std::vector<std::string> keys = SortedKeysOf(*parsed);
  const std::unique_lock lock(gate_);
  table_ = std::move(*parsed);
  keyIndex_ = std::move(keys);
  packBytes_.clear();
  packEntryCount_ = 0;
  ClearSbdLocked();
  ready_ = true;
  return true;
}

bool AutoCorrectDictionary::LoadFromPackBytes(std::string_view packBytes) {
  if (packBytes.size() > kMaxBinaryBytes) {
    return false;
  }
  const std::optional<AcPackView> view = ParseAcPack(packBytes);
  if (!view.has_value()) {
    return false;
  }
  const std::unique_lock lock(gate_);
  packBytes_.assign(packBytes);
  packEntryCount_ = view->entryCount;
  packSections_ = PackSections{
      .entryCount = view->entryCount,
      .nodeCount = view->nodeCount,
      .poolCount = view->poolCount,
      .terminalCount = view->terminalCount,
      .nodesOffset = view->nodesOffset,
      .terminalsOffset = view->terminalsOffset,
      .entriesOffset = view->entriesOffset,
      .poolBlocksOffset = view->poolBlocksOffset,
      .poolOffset = view->poolOffset,
      .bodySize = view->bodySize,
  };
  table_.clear();
  keyIndex_.clear();
  ClearSbdLocked();
  ready_ = true;
  return true;
}

bool AutoCorrectDictionary::PackLookup(std::string_view key, std::string &output) const {
  const AcPackView view{
      .entryCount = packSections_.entryCount,
      .nodeCount = packSections_.nodeCount,
      .poolCount = packSections_.poolCount,
      .terminalCount = packSections_.terminalCount,
      .nodesOffset = packSections_.nodesOffset,
      .terminalsOffset = packSections_.terminalsOffset,
      .entriesOffset = packSections_.entriesOffset,
      .poolBlocksOffset = packSections_.poolBlocksOffset,
      .poolOffset = packSections_.poolOffset,
      .bodySize = packSections_.bodySize,
  };
  const std::int64_t node = AcWalk(packBytes_, view, key);
  if (node < 0) {
    return false;
  }
  const std::int64_t entry = AcTerminalEntry(packBytes_, view, node);
  if (entry < 0) {
    return false;
  }
  const std::uint32_t valueIndex =
      ReadU32(packBytes_, view.entriesOffset + (static_cast<std::size_t>(entry) * 8) + 4);
  output = AcPoolString(packBytes_, view, valueIndex);
  return true;
}

std::vector<std::string> AutoCorrectDictionary::PackKeysWithPrefix(std::string_view prefix,
                                                                   std::size_t maxResults) const {
  // Entries are sorted by key, so the prefix range is one binary search
  // plus a scan of that range only -- no subtree walk over the sparse
  // byte-alphabet double array.
  const AcPackView view{
      .entryCount = packSections_.entryCount,
      .nodeCount = packSections_.nodeCount,
      .poolCount = packSections_.poolCount,
      .terminalCount = packSections_.terminalCount,
      .nodesOffset = packSections_.nodesOffset,
      .terminalsOffset = packSections_.terminalsOffset,
      .entriesOffset = packSections_.entriesOffset,
      .poolBlocksOffset = packSections_.poolBlocksOffset,
      .poolOffset = packSections_.poolOffset,
      .bodySize = packSections_.bodySize,
  };
  const auto entryKey = [&](std::uint32_t index) {
    return AcPoolString(packBytes_, view, ReadU32(packBytes_, view.entriesOffset + (index * 8ULL)));
  };
  std::uint32_t low = 0;
  std::uint32_t high = view.entryCount;
  while (low < high) {
    const std::uint32_t mid = low + ((high - low) / 2);
    if (entryKey(mid) < prefix) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  // Each key in the range is decoded to test the prefix, but only
  // the bounded top-K winners are kept: a wide prefix must not copy
  // every matching key out of the pool.
  BoundedTopK<std::string, KeyView> ranked(maxResults, KeyView{});
  for (std::uint32_t i = low; i < view.entryCount; ++i) {
    std::string key = entryKey(i);
    if (!key.starts_with(prefix)) {
      break;
    }
    if (key.size() > prefix.size()) {
      ranked.Offer(std::move(key));
    }
  }
  return ranked.Finish();
}

std::unordered_map<std::string, std::string> AutoCorrectDictionary::PackSnapshot() const {
  std::unordered_map<std::string, std::string> entries;
  const AcPackView view{
      .entryCount = packSections_.entryCount,
      .nodeCount = packSections_.nodeCount,
      .poolCount = packSections_.poolCount,
      .terminalCount = packSections_.terminalCount,
      .nodesOffset = packSections_.nodesOffset,
      .terminalsOffset = packSections_.terminalsOffset,
      .entriesOffset = packSections_.entriesOffset,
      .poolBlocksOffset = packSections_.poolBlocksOffset,
      .poolOffset = packSections_.poolOffset,
      .bodySize = packSections_.bodySize,
  };
  entries.reserve(view.entryCount);
  for (std::uint32_t i = 0; i < view.entryCount; ++i) {
    const std::size_t at = view.entriesOffset + (static_cast<std::size_t>(i) * 8);
    entries.emplace(AcPoolString(packBytes_, view, ReadU32(packBytes_, at)),
                    AcPoolString(packBytes_, view, ReadU32(packBytes_, at + 4)));
  }
  return entries;
}

// ---- Sorted .sbd dictionary (dictc output) -------------------------------
// Layout: 64-byte header, fixed 16-byte records sorted by key, a raw
// string pool (key and value bytes, no encoding to decode), and an
// 8-byte FNV-1a checksum trailer. All integers are little-endian.
// Record: keyOffset u32 | keyLength u16 | valueLength u16 |
// valueOffset u32 | weightQ u8 | flags u8 | reserved u16. Offsets
// are relative to the pool start. Exact lookup is a binary search
// over the records comparing pool bytes in place; a prefix is the
// contiguous record range starting at its lower bound.
namespace {

constexpr std::string_view kSbdMagic = "SBDT0001";
constexpr std::size_t kSbdHeaderBytes = 64;
constexpr std::size_t kSbdRecordBytes = 16;
constexpr std::size_t kSbdMaxEntries = kMaxDictionaryEntries;

void AppendU16(std::string &out, std::uint16_t value) {
  const auto bits = static_cast<std::uint32_t>(value);
  out.push_back(static_cast<char>(bits & 0xffU));
  out.push_back(static_cast<char>((bits >> 8U) & 0xffU));
}

std::uint16_t ReadU16(std::string_view bytes, std::size_t offset) {
  const auto low = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset]));
  const auto high = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + 1]));
  return static_cast<std::uint16_t>(low | (high << 8U));
}

struct SbdView {
  std::uint32_t entryCount = 0;
  std::size_t recordsOffset = 0;
  std::size_t poolOffset = 0;
  std::size_t poolBytes = 0;
};

std::string_view SbdRecordKey(std::string_view bytes, const SbdView &view, std::size_t index) {
  const std::size_t at = view.recordsOffset + (index * kSbdRecordBytes);
  return bytes.substr(view.poolOffset + ReadU32(bytes, at), ReadU16(bytes, at + 4));
}

std::string_view SbdRecordValue(std::string_view bytes, const SbdView &view, std::size_t index) {
  const std::size_t at = view.recordsOffset + (index * kSbdRecordBytes);
  return bytes.substr(view.poolOffset + ReadU32(bytes, at + 8), ReadU16(bytes, at + 6));
}

// Validates magic, version, section arithmetic, checksum, every
// record's pool bounds, and strict key order, so the binary search
// can trust the image without re-checking on the keystroke path.
std::optional<SbdView> ParseSbd(std::string_view bytes) {
  if (bytes.size() < kSbdHeaderBytes + 8 || bytes.size() > kMaxBinaryBytes ||
      !bytes.starts_with(kSbdMagic)) {
    return std::nullopt;
  }
  SbdView view;
  view.entryCount = ReadU32(bytes, 12);
  view.recordsOffset = ReadU32(bytes, 16);
  view.poolOffset = ReadU32(bytes, 20);
  view.poolBytes = ReadU32(bytes, 24);
  const std::size_t bodySize = bytes.size() - 8;
  // Header caps and section arithmetic before the checksum scan.
  if (ReadU32(bytes, 8) != 1 || view.entryCount == 0 || view.entryCount > kSbdMaxEntries ||
      view.recordsOffset != kSbdHeaderBytes ||
      view.poolOffset !=
          view.recordsOffset + (static_cast<std::uint64_t>(view.entryCount) * kSbdRecordBytes) ||
      static_cast<std::uint64_t>(view.poolOffset) + view.poolBytes != bodySize) {
    return std::nullopt;
  }
  std::uint64_t stored = 0;
  for (unsigned int i = 0; i < 8U; ++i) {
    stored |= static_cast<std::uint64_t>(
                  static_cast<unsigned char>(bytes[bytes.size() - 8 + static_cast<std::size_t>(i)]))
              << (8U * i);
  }
  if (stored != AcPackChecksum(bytes.substr(0, bytes.size() - 8))) {
    return std::nullopt;
  }
  std::string_view previousKey;
  for (std::uint32_t i = 0; i < view.entryCount; ++i) {
    const std::size_t at = view.recordsOffset + (static_cast<std::size_t>(i) * kSbdRecordBytes);
    const std::size_t keyOffset = ReadU32(bytes, at);
    const std::size_t keyLength = ReadU16(bytes, at + 4);
    const std::size_t valueLength = ReadU16(bytes, at + 6);
    const std::size_t valueOffset = ReadU32(bytes, at + 8);
    // Empty values, unknown flag bits and a nonzero reserved field
    // are not version-1 images dictc or the editor can produce.
    if (keyLength == 0 || valueLength == 0 || keyOffset + keyLength > view.poolBytes ||
        valueOffset + valueLength > view.poolBytes ||
        (static_cast<unsigned char>(bytes[at + 13]) & ~1U) != 0 || ReadU16(bytes, at + 14) != 0) {
      return std::nullopt;
    }
    const std::string_view key = SbdRecordKey(bytes, view, i);
    if (i > 0 && !(previousKey < key)) {
      return std::nullopt;
    }
    previousKey = key;
  }
  return view;
}

// First record whose key is not smaller than target.
std::size_t SbdLowerBound(std::string_view bytes, const SbdView &view, std::string_view target) {
  std::size_t low = 0;
  std::size_t high = view.entryCount;
  while (low < high) {
    const std::size_t mid = low + ((high - low) / 2);
    if (SbdRecordKey(bytes, view, mid) < target) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  return low;
}

} // namespace

std::string AutoCorrectDictionary::BuildSbd(std::span<const SbdEntry> entries) {
  std::vector<SbdEntry> sorted(entries.begin(), entries.end());
  std::ranges::stable_sort(
      sorted, [](const SbdEntry &left, const SbdEntry &right) { return left.key < right.key; });
  // Duplicate keys keep the last entry, matching the text loaders.
  std::vector<SbdEntry> unique;
  unique.reserve(sorted.size());
  for (SbdEntry &entry : sorted) {
    if (entry.key.empty() || entry.key.size() > 0xffffU || entry.value.size() > 0xffffU) {
      continue;
    }
    if (!unique.empty() && unique.back().key == entry.key) {
      unique.back() = std::move(entry);
    } else {
      unique.push_back(std::move(entry));
    }
  }

  std::string pool;
  std::string records;
  for (const SbdEntry &entry : unique) {
    AppendU32(records, static_cast<std::uint32_t>(pool.size()));
    AppendU16(records, static_cast<std::uint16_t>(entry.key.size()));
    AppendU16(records, static_cast<std::uint16_t>(entry.value.size()));
    pool.append(entry.key);
    AppendU32(records, static_cast<std::uint32_t>(pool.size()));
    pool.append(entry.value);
    records.push_back(static_cast<char>(entry.weightQ));
    records.push_back(static_cast<char>(entry.flags));
    AppendU16(records, 0);
  }

  const std::size_t recordsOffset = kSbdHeaderBytes;
  const std::size_t poolOffset = recordsOffset + records.size();
  std::string out(kSbdMagic);
  AppendU32(out, 1); // version
  AppendU32(out, static_cast<std::uint32_t>(unique.size()));
  AppendU32(out, static_cast<std::uint32_t>(recordsOffset));
  AppendU32(out, static_cast<std::uint32_t>(poolOffset));
  AppendU32(out, static_cast<std::uint32_t>(pool.size()));
  out.resize(kSbdHeaderBytes, '\0');
  out.append(records);
  out.append(pool);
  const std::uint64_t checksum = AcPackChecksum(out);
  for (unsigned int i = 0; i < 8U; ++i) {
    out.push_back(static_cast<char>((checksum >> (8U * i)) & 0xffU));
  }
  return out;
}

std::string
AutoCorrectDictionary::BuildSbd(const std::unordered_map<std::string, std::string> &entries) {
  std::vector<SbdEntry> table;
  table.reserve(entries.size());
  for (const auto &[key, value] : entries) {
    table.push_back(SbdEntry{
        .key = key,
        .value = value,
        .weightQ = 128,
        .flags = static_cast<std::uint8_t>(key == value ? 1 : 0),
    });
  }
  return BuildSbd(table);
}

void AutoCorrectDictionary::ClearSbdLocked() {
  sbdOwner_.reset();
  sbdBytes_ = {};
  sbdEntryCount_ = 0;
  sbdRecordsOffset_ = 0;
  sbdPoolOffset_ = 0;
}

bool AutoCorrectDictionary::LoadFromSbd(std::span<const std::byte> sbdBytes,
                                        std::shared_ptr<const void> owner) {
  if (sbdBytes.size() > kMaxBinaryBytes) {
    return false;
  }
  const std::string_view bytes(reinterpret_cast<const char *>(sbdBytes.data()), sbdBytes.size());
  const std::optional<SbdView> view = ParseSbd(bytes);
  if (!view.has_value()) {
    return false;
  }
  const std::unique_lock lock(gate_);
  sbdOwner_ = std::move(owner);
  sbdBytes_ = bytes;
  sbdEntryCount_ = view->entryCount;
  sbdRecordsOffset_ = view->recordsOffset;
  sbdPoolOffset_ = view->poolOffset;
  table_.clear();
  keyIndex_.clear();
  packBytes_.clear();
  packEntryCount_ = 0;
  ready_ = true;
  return true;
}

bool AutoCorrectDictionary::LoadFromSbdBytes(std::string_view sbdBytes) {
  if (sbdBytes.size() > kMaxBinaryBytes) {
    return false; // refuse before copying the bytes into owned storage
  }
  auto owned = std::make_shared<const std::string>(sbdBytes);
  const std::span<const std::byte> bytes(reinterpret_cast<const std::byte *>(owned->data()),
                                         owned->size());
  return LoadFromSbd(bytes, std::move(owned));
}

bool AutoCorrectDictionary::SbdLookup(std::string_view key, std::string &output) const {
  const SbdView view{
      .entryCount = static_cast<std::uint32_t>(sbdEntryCount_),
      .recordsOffset = sbdRecordsOffset_,
      .poolOffset = sbdPoolOffset_,
      .poolBytes = 0,
  };
  const std::size_t at = SbdLowerBound(sbdBytes_, view, key);
  if (at >= sbdEntryCount_ || SbdRecordKey(sbdBytes_, view, at) != key) {
    return false;
  }
  output.assign(SbdRecordValue(sbdBytes_, view, at));
  return true;
}

std::vector<std::string> AutoCorrectDictionary::SbdKeysWithPrefix(std::string_view prefix,
                                                                  std::size_t maxResults) const {
  const SbdView view{
      .entryCount = static_cast<std::uint32_t>(sbdEntryCount_),
      .recordsOffset = sbdRecordsOffset_,
      .poolOffset = sbdPoolOffset_,
      .poolBytes = 0,
  };
  BoundedTopK<std::string_view, KeyView> ranked(maxResults, KeyView{});
  for (std::size_t i = SbdLowerBound(sbdBytes_, view, prefix); i < sbdEntryCount_; ++i) {
    const std::string_view key = SbdRecordKey(sbdBytes_, view, i);
    if (!key.starts_with(prefix)) {
      break;
    }
    if (key.size() > prefix.size()) {
      ranked.Offer(key);
    }
  }
  const std::vector<std::string_view> winners = ranked.Finish();
  std::vector<std::string> matches;
  matches.reserve(winners.size());
  for (const std::string_view key : winners) {
    matches.emplace_back(key);
  }
  return matches;
}

std::unordered_map<std::string, std::string> AutoCorrectDictionary::SbdSnapshot() const {
  const SbdView view{
      .entryCount = static_cast<std::uint32_t>(sbdEntryCount_),
      .recordsOffset = sbdRecordsOffset_,
      .poolOffset = sbdPoolOffset_,
      .poolBytes = 0,
  };
  std::unordered_map<std::string, std::string> entries;
  entries.reserve(sbdEntryCount_);
  for (std::size_t i = 0; i < sbdEntryCount_; ++i) {
    entries.emplace(std::string(SbdRecordKey(sbdBytes_, view, i)),
                    std::string(SbdRecordValue(sbdBytes_, view, i)));
  }
  return entries;
}

} // namespace suborno::engine
