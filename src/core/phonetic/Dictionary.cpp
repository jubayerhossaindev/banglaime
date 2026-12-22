// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Dictionary.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <utility>

namespace suborno::engine {
namespace {

// A read head over the JSON text. Every parse step either consumes exactly
// what it recognises or reports failure without the caller having to reason
// about partial progress: a failed load is discarded wholesale.
struct Cursor {
  std::string_view text;
  std::size_t at = 0;

  [[nodiscard]] bool Done() const { return at >= text.size(); }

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
    const std::optional<std::uint32_t> nibble =
        HexDigit(cursor.text[cursor.at]);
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
  char tail[3];
  int tailLength = 0;
  std::uint32_t rest = bits;
  // Each extra continuation byte leaves fewer bits for the lead byte:
  // five, then four, then three. Keep peeling while the remainder is
  // too wide for the lead byte that the current length would use.
  constexpr std::uint32_t kLeadCapacity[] = {0x80U, 0x20U, 0x10U};
  while (tailLength < 3 && rest >= kLeadCapacity[tailLength]) {
    tail[tailLength++] = static_cast<char>(0x80U | (rest & 0x3FU));
    rest >>= 6U;
  }
  constexpr std::uint32_t kLeadMarks[] = {0U, 0xC0U, 0xE0U, 0xF0U};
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
  const std::uint32_t joined =
      0x10000U + (((*first - 0xD800U) << 10U) | (*second - 0xDC00U));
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
  Cursor cursor{document};
  cursor.SkipBlanks();
  if (!cursor.Eat('{')) {
    return std::nullopt;
  }
  RuleTable rules;
  cursor.SkipBlanks();
  if (!cursor.Eat('}')) {
    while (true) {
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
  std::sort(keys.begin(), keys.end());
  return keys;
}

} // namespace

bool AutoCorrectDictionary::LoadFromFile(const std::string &path) {
  // The path arrives as UTF-8 bytes; handing it to the filesystem as
  // char8_t keeps non-ASCII directory names intact on Windows too.
  const std::u8string utf8Path(path.begin(), path.end());
  std::ifstream input(std::filesystem::path(utf8Path), std::ios::binary);
  if (!input.is_open()) {
    return false;
  }
  const std::string document{std::istreambuf_iterator<char>(input),
                             std::istreambuf_iterator<char>()};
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
  ready_ = true;
  return true;
}

void AutoCorrectDictionary::Clear() {
  const std::unique_lock lock(gate_);
  table_.clear();
  keyIndex_.clear();
  ready_ = false;
}

bool AutoCorrectDictionary::Lookup(std::string_view key,
                                   std::string &output) const {
  const std::shared_lock lock(gate_);
  const auto found = table_.find(std::string(key));
  if (found == table_.end()) {
    return false;
  }
  output = found->second;
  return true;
}

bool AutoCorrectDictionary::ResolveAutoCorrect(std::string_view input,
                                               std::string &output,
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
  const std::unique_lock lock(gate_);
  if (!table_.contains(key)) {
    const auto slot = std::lower_bound(keyIndex_.begin(), keyIndex_.end(), key);
    keyIndex_.insert(slot, key);
  }
  table_.insert_or_assign(std::move(key), std::move(value));
  ready_ = true;
}

std::vector<std::string>
AutoCorrectDictionary::FindKeysWithPrefix(std::string_view prefix,
                                          std::size_t maxResults) const {
  std::vector<std::string> matches;
  if (prefix.empty() || maxResults == 0) {
    return matches;
  }
  const std::shared_lock lock(gate_);
  // Every key carrying this prefix sits in one unbroken stretch of the
  // sorted index. Rank pointers into that stretch and copy only the
  // winners, so a wide prefix does not allocate a string per match.
  std::vector<const std::string *> ranked;
  auto at =
      std::lower_bound(keyIndex_.begin(), keyIndex_.end(), prefix,
                       [](const std::string &key, std::string_view value) {
                         return std::string_view(key) < value;
                       });
  for (; at != keyIndex_.end() && at->starts_with(prefix); ++at) {
    if (at->size() > prefix.size()) {
      ranked.push_back(&*at);
    }
  }
  const auto closerFirst = [](const std::string *left,
                              const std::string *right) {
    if (left->size() != right->size()) {
      return left->size() < right->size();
    }
    return *left < *right;
  };
  if (ranked.size() > maxResults) {
    std::partial_sort(ranked.begin(),
                      ranked.begin() + static_cast<std::ptrdiff_t>(maxResults),
                      ranked.end(), closerFirst);
    ranked.resize(maxResults);
  } else {
    std::sort(ranked.begin(), ranked.end(), closerFirst);
  }
  matches.reserve(ranked.size());
  for (const std::string *key : ranked) {
    matches.push_back(*key);
  }
  return matches;
}

std::unordered_map<std::string, std::string>
AutoCorrectDictionary::SnapshotEntries() const {
  const std::shared_lock lock(gate_);
  return table_;
}

std::size_t AutoCorrectDictionary::Size() const {
  const std::shared_lock lock(gate_);
  return table_.size();
}

bool AutoCorrectDictionary::IsLoaded() const {
  const std::shared_lock lock(gate_);
  return ready_;
}

} // namespace suborno::engine
