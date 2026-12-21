// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived in part from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Dictionary.h"
#include "Unicode.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace suborno::engine {

namespace {

bool ParseHex4(std::string_view s, size_t pos, uint32_t &out) {
  if (pos + 4 > s.size())
    return false;
  uint32_t val = 0;
  for (size_t i = 0; i < 4; ++i) {
    char c = s[pos + i];
    val <<= 4;
    if (c >= '0' && c <= '9')
      val |= static_cast<uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f')
      val |= static_cast<uint32_t>(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F')
      val |= static_cast<uint32_t>(c - 'A' + 10);
    else
      return false;
  }
  out = val;
  return true;
}

bool ParseJsonString(std::string_view json, size_t &pos, std::string &out) {
  out.clear();
  if (pos >= json.size() || json[pos] != '"')
    return false;
  ++pos;
  while (pos < json.size()) {
    char ch = json[pos++];
    if (ch == '"') {
      return true;
    }
    if (static_cast<unsigned char>(ch) < 0x20) {
      return false;
    }
    if (ch == '\\') {
      if (pos >= json.size())
        return false;
      char esc = json[pos++];
      switch (esc) {
      case '"':
        out.push_back('"');
        break;
      case '\\':
        out.push_back('\\');
        break;
      case '/':
        out.push_back('/');
        break;
      case 'b':
        out.push_back('\b');
        break;
      case 'f':
        out.push_back('\f');
        break;
      case 'n':
        out.push_back('\n');
        break;
      case 'r':
        out.push_back('\r');
        break;
      case 't':
        out.push_back('\t');
        break;
      case 'u': {
        uint32_t cp = 0;
        if (!ParseHex4(json, pos, cp))
          return false;
        pos += 4;
        if (cp >= 0xD800 && cp <= 0xDBFF) {
          if (pos + 6 > json.size() || json[pos] != '\\' || json[pos + 1] != 'u') {
            return false;
          }
          uint32_t low = 0;
          if (!ParseHex4(json, pos + 2, low) || low < 0xDC00 || low > 0xDFFF) {
            return false;
          }
          cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
          pos += 6;
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
          return false;
        } else if (cp > 0x10FFFF) {
          return false;
        }
        std::u32string u32(1, static_cast<char32_t>(cp));
        out += unicode::Utf32ToUtf8(u32);
        break;
      }
      default:
        // RFC 8259 permits only the standard JSON string escapes.
        return false;
      }
    } else {
      out.push_back(ch);
    }
  }
  return false;
}

void SkipWhitespace(std::string_view s, size_t &pos) {
  while (pos < s.size()) {
    unsigned char c = static_cast<unsigned char>(s[pos]);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      ++pos;
    } else {
      break;
    }
  }
}

} // namespace

bool AutoCorrectDictionary::LoadFromFile(const std::string &path) {
  std::filesystem::path fsPath(reinterpret_cast<const char8_t *>(path.data()),
                               reinterpret_cast<const char8_t *>(path.data() + path.size()));
  std::ifstream in(fsPath, std::ios::binary);
  if (!in.is_open()) {
    return false;
  }
  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return LoadFromJsonString(content);
}

bool AutoCorrectDictionary::LoadFromJsonString(std::string_view jsonContent) {
  std::unordered_map<std::string, std::string> parsed;
  size_t pos = 0;
  SkipWhitespace(jsonContent, pos);
  if (pos >= jsonContent.size() || jsonContent[pos] != '{') {
    return false;
  }
  ++pos;

  bool seenEntry = false;
  while (pos < jsonContent.size()) {
    SkipWhitespace(jsonContent, pos);
    if (pos < jsonContent.size() && jsonContent[pos] == ',') {
      // A comma is only valid between entries: reject leading and doubled
      // commas instead of silently accepting malformed JSON (BUG-015).
      if (!seenEntry) {
        return false;
      }
      seenEntry = false;
      ++pos;
      SkipWhitespace(jsonContent, pos);
      if (pos >= jsonContent.size() || jsonContent[pos] == '}') {
        return false;
      }
    }
    if (pos >= jsonContent.size())
      return false;
    if (jsonContent[pos] == '}') {
      ++pos;
      SkipWhitespace(jsonContent, pos);
      if (pos != jsonContent.size()) {
        return false;
      }
      std::unique_lock lock(mutex_);
      entries_ = std::move(parsed);
      loaded_ = true;
      return true;
    }
    if (jsonContent[pos] != '"') {
      return false;
    }
    std::string key;
    if (!ParseJsonString(jsonContent, pos, key)) {
      return false;
    }
    SkipWhitespace(jsonContent, pos);
    if (pos >= jsonContent.size() || jsonContent[pos] != ':') {
      return false;
    }
    ++pos;
    SkipWhitespace(jsonContent, pos);
    if (pos >= jsonContent.size() || jsonContent[pos] != '"') {
      return false;
    }
    std::string val;
    if (!ParseJsonString(jsonContent, pos, val)) {
      return false;
    }
    // Older releases appended custom-rule overrides as duplicate object keys.
    // Preserve their last-value-wins behavior when loading existing user data.
    parsed[std::move(key)] = std::move(val);
    seenEntry = true;
    SkipWhitespace(jsonContent, pos);
    if (pos >= jsonContent.size())
      return false;
    if (jsonContent[pos] != ',' && jsonContent[pos] != '}') {
      return false;
    }
  }
  return false;
}

void AutoCorrectDictionary::Clear() {
  std::unique_lock lock(mutex_);
  entries_.clear();
  loaded_ = false;
}

bool AutoCorrectDictionary::Lookup(std::string_view key, std::string &output) const {
  std::shared_lock lock(mutex_);
  auto it = entries_.find(std::string(key));
  if (it != entries_.end()) {
    output = it->second;
    return true;
  }
  return false;
}

bool AutoCorrectDictionary::ResolveAutoCorrect(std::string_view input, std::string &output,
                                               bool enabled) const {
  if (!enabled) {
    output.assign(input);
    return false;
  }
  if (Lookup(input, output)) {
    return (input == output);
  }
  output.assign(input);
  return false;
}

void AutoCorrectDictionary::SetEntry(std::string key, std::string value) {
  std::unique_lock lock(mutex_);
  entries_[std::move(key)] = std::move(value);
  loaded_ = true;
}

std::unordered_map<std::string, std::string> AutoCorrectDictionary::SnapshotEntries() const {
  std::shared_lock lock(mutex_);
  return entries_;
}

size_t AutoCorrectDictionary::Size() const {
  std::shared_lock lock(mutex_);
  return entries_.size();
}

bool AutoCorrectDictionary::IsLoaded() const {
  std::shared_lock lock(mutex_);
  return loaded_;
}

} // namespace suborno::engine
