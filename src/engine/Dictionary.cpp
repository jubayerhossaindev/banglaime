// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived in part from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#include "Dictionary.h"
#include "Unicode.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <mutex>

namespace suborno::engine {

namespace {

constexpr std::uintmax_t kMaximumDictionaryBytes = 16u * 1024u * 1024u;

bool ParseHex4(std::string_view s, size_t pos, uint32_t& out) {
  if (pos > s.size() || s.size() - pos < 4) return false;
  uint32_t val = 0;
  for (size_t i = 0; i < 4; ++i) {
    char c = s[pos + i];
    val <<= 4;
    if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(c - 'A' + 10);
    else return false;
  }
  out = val;
  return true;
}

bool ParseJsonString(std::string_view json, size_t& pos, std::string& out) {
  out.clear();
  if (pos >= json.size() || json[pos] != '"') return false;
  ++pos;
  while (pos < json.size()) {
    const unsigned char ch = static_cast<unsigned char>(json[pos++]);
    if (ch == '"') return true;
    if (ch < 0x20) return false;

    if (ch != '\\') {
      out.push_back(static_cast<char>(ch));
      continue;
    }

    if (pos >= json.size()) return false;
    const char esc = json[pos++];
    switch (esc) {
      case '"':  out.push_back('"'); break;
      case '\\': out.push_back('\\'); break;
      case '/':  out.push_back('/'); break;
      case 'b':  out.push_back('\b'); break;
      case 'f':  out.push_back('\f'); break;
      case 'n':  out.push_back('\n'); break;
      case 'r':  out.push_back('\r'); break;
      case 't':  out.push_back('\t'); break;
      case 'u': {
        uint32_t cp = 0;
        if (!ParseHex4(json, pos, cp)) return false;
        pos += 4;

        if (cp >= 0xD800 && cp <= 0xDBFF) {
          // A high surrogate is only valid when immediately followed by a
          // well-formed low-surrogate escape.
          if (json.size() - pos < 6 || json[pos] != '\\' || json[pos + 1] != 'u') {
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
        }

        const std::u32string codePoint(1, static_cast<char32_t>(cp));
        out += unicode::Utf32ToUtf8(codePoint);
        break;
      }
      default:
        // Unknown escape sequences are invalid JSON, not literal characters.
        return false;
    }
  }
  return false;
}

bool IsValidUtf8(std::string_view text) {
  const auto continuation = [](unsigned char value) {
    return (value & 0xC0U) == 0x80U;
  };

  size_t index = 0;
  while (index < text.size()) {
    const unsigned char lead = static_cast<unsigned char>(text[index]);
    if (lead <= 0x7F) {
      ++index;
      continue;
    }

    if (lead >= 0xC2 && lead <= 0xDF) {
      if (text.size() - index < 2 ||
          !continuation(static_cast<unsigned char>(text[index + 1]))) {
        return false;
      }
      index += 2;
      continue;
    }

    if (lead >= 0xE0 && lead <= 0xEF) {
      if (text.size() - index < 3) return false;
      const unsigned char second = static_cast<unsigned char>(text[index + 1]);
      const unsigned char third = static_cast<unsigned char>(text[index + 2]);
      if (!continuation(third)) return false;
      if (lead == 0xE0) {
        if (second < 0xA0 || second > 0xBF) return false;
      } else if (lead == 0xED) {
        if (second < 0x80 || second > 0x9F) return false;
      } else if (!continuation(second)) {
        return false;
      }
      index += 3;
      continue;
    }

    if (lead >= 0xF0 && lead <= 0xF4) {
      if (text.size() - index < 4) return false;
      const unsigned char second = static_cast<unsigned char>(text[index + 1]);
      const unsigned char third = static_cast<unsigned char>(text[index + 2]);
      const unsigned char fourth = static_cast<unsigned char>(text[index + 3]);
      if (!continuation(third) || !continuation(fourth)) return false;
      if (lead == 0xF0) {
        if (second < 0x90 || second > 0xBF) return false;
      } else if (lead == 0xF4) {
        if (second < 0x80 || second > 0x8F) return false;
      } else if (!continuation(second)) {
        return false;
      }
      index += 4;
      continue;
    }

    return false;
  }
  return true;
}

void SkipWhitespace(std::string_view s, size_t& pos) {
  while (pos < s.size()) {
    unsigned char c = static_cast<unsigned char>(s[pos]);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      ++pos;
    } else {
      break;
    }
  }
}

}  // namespace

bool AutoCorrectDictionary::LoadFromFile(const std::string& path) {
  std::filesystem::path fsPath(
      reinterpret_cast<const char8_t*>(path.data()),
      reinterpret_cast<const char8_t*>(path.data() + path.size()));
  std::error_code fileSizeError;
  const std::uintmax_t fileSize = std::filesystem::file_size(fsPath, fileSizeError);
  if (fileSizeError || fileSize > kMaximumDictionaryBytes) {
    return false;
  }

  std::ifstream in(fsPath, std::ios::binary);
  if (!in.is_open()) {
    return false;
  }

  // Read exactly the size that was checked above. Reject shrink/growth races
  // instead of letting a concurrently replaced file bypass the size limit.
  std::string content(static_cast<size_t>(fileSize), '\\0');
  if (fileSize > 0) {
    in.read(content.data(), static_cast<std::streamsize>(fileSize));
    if (in.gcount() != static_cast<std::streamsize>(fileSize) || in.bad()) {
      return false;
    }
  }
  if (in.peek() != std::char_traits<char>::eof() || in.bad()) {
    return false;
  }
  return LoadFromJsonString(content);
}

bool AutoCorrectDictionary::LoadFromJsonString(std::string_view jsonContent) {
  if (jsonContent.size() > kMaximumDictionaryBytes || !IsValidUtf8(jsonContent)) return false;

  std::unordered_map<std::string, std::string> parsed;
  size_t pos = 0;
  SkipWhitespace(jsonContent, pos);
  if (pos >= jsonContent.size() || jsonContent[pos] != '{') {
    return false;
  }
  ++pos;
  SkipWhitespace(jsonContent, pos);

  if (pos < jsonContent.size() && jsonContent[pos] == '}') {
    ++pos;
    SkipWhitespace(jsonContent, pos);
    if (pos != jsonContent.size()) return false;
    std::unique_lock lock(mutex_);
    entries_.clear();
    loaded_ = true;
    return true;
  }

  while (pos < jsonContent.size()) {
    std::string key;
    if (!ParseJsonString(jsonContent, pos, key)) return false;

    SkipWhitespace(jsonContent, pos);
    if (pos >= jsonContent.size() || jsonContent[pos] != ':') return false;
    ++pos;

    SkipWhitespace(jsonContent, pos);
    std::string value;
    if (!ParseJsonString(jsonContent, pos, value)) return false;
    parsed[std::move(key)] = std::move(value);

    SkipWhitespace(jsonContent, pos);
    if (pos >= jsonContent.size()) return false;
    if (jsonContent[pos] == '}') {
      ++pos;
      SkipWhitespace(jsonContent, pos);
      if (pos != jsonContent.size()) return false;

      std::unique_lock lock(mutex_);
      entries_ = std::move(parsed);
      loaded_ = true;
      return true;
    }
    if (jsonContent[pos] != ',') return false;
    ++pos;
    SkipWhitespace(jsonContent, pos);
    // Reject a trailing comma rather than treating it as a complete object.
    if (pos >= jsonContent.size() || jsonContent[pos] == '}') return false;
  }
  return false;
}
void AutoCorrectDictionary::Clear() {
  std::unique_lock lock(mutex_);
  entries_.clear();
  loaded_ = false;
}

bool AutoCorrectDictionary::Lookup(std::string_view key, std::string& output) const {
  std::shared_lock lock(mutex_);
  auto it = entries_.find(std::string(key));
  if (it != entries_.end()) {
    output = it->second;
    return true;
  }
  return false;
}

bool AutoCorrectDictionary::ResolveAutoCorrect(std::string_view input, std::string& output, bool enabled) const {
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

size_t AutoCorrectDictionary::Size() const {
  std::shared_lock lock(mutex_);
  return entries_.size();
}

bool AutoCorrectDictionary::IsLoaded() const {
  std::shared_lock lock(mutex_);
  return loaded_;
}

}  // namespace suborno::engine
