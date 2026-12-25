// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// dictc: build-time dictionary compiler.
//
//   suborno_dictc <autocorrect.tsv> <autocorrect.sbd>
//
// Source form (UTF-8, LF, tab-separated, '#' comment lines):
//   key<TAB>value[<TAB>weight 0-1000[<TAB>flags]]
// flags is "literal" (requires key == value) or "0". Weight defaults
// to 500 and is quantized to one byte in the image. Duplicate keys,
// empty key/value, a key over 64 bytes, a value over 65535 bytes,
// non-UTF-8 or control bytes, and malformed weight/flags
// are build errors, never silently dropped rules.
//
// Output is the sorted .sbd image the runtime memory-maps: records
// sorted by key over a raw string pool, binary-searched in place.
// The compiler round-trips its own output through the runtime
// loader and verifies every rule before writing, so a broken image
// fails the build instead of reaching a user's PC. Identical input
// produces a byte-identical image.

#include "Dictionary.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

using suborno::engine::AutoCorrectDictionary;
using SbdEntry = AutoCorrectDictionary::SbdEntry;

std::vector<std::string_view> SplitTabs(std::string_view line) {
  std::vector<std::string_view> fields;
  std::size_t at = 0;
  while (true) {
    const std::size_t tab = line.find('\t', at);
    if (tab == std::string_view::npos) {
      fields.push_back(line.substr(at));
      return fields;
    }
    fields.push_back(line.substr(at, tab - at));
    at = tab + 1;
  }
}

// Strict UTF-8 with no control characters, matching the runtime TSV
// loader: invalid bytes must fail the build, not compile into the
// .sbd pool and surface as mojibake at typing time.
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

bool ParseWeight(std::string_view text, std::uint8_t &weightQ) {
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
  if (weight > 1000) {
    return false;
  }
  weightQ = static_cast<std::uint8_t>(((weight * 255) + 500) / 1000);
  return true;
}

bool ParseTsv(std::string_view document, std::vector<SbdEntry> &entries, std::string &error) {
  // A UTF-8 BOM (Windows editors add one) is not part of the first
  // key; without this the first rule silently never matches.
  if (document.starts_with("\xEF\xBB\xBF")) {
    document.remove_prefix(3);
  }
  std::unordered_set<std::string> seen;
  std::size_t at = 0;
  std::size_t lineNumber = 0;
  while (at < document.size()) {
    const std::size_t newline = document.find('\n', at);
    std::string_view line = document.substr(
        at, newline == std::string_view::npos ? std::string_view::npos : newline - at);
    at = newline == std::string_view::npos ? document.size() : newline + 1;
    ++lineNumber;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const std::vector<std::string_view> fields = SplitTabs(line);
    const auto fail = [&](const char *message) {
      error = "line " + std::to_string(lineNumber) + ": " + message;
      return false;
    };
    if (fields.size() < 2 || fields.size() > 4) {
      return fail("expected key<TAB>value[<TAB>weight[<TAB>flags]]");
    }
    if (fields[0].empty() || fields[0].size() > 64) {
      return fail("key must be 1-64 bytes");
    }
    if (fields[1].empty() || fields[1].size() > 0xffffU) {
      return fail("value must be 1-65535 bytes");
    }
    if (!ValidTsvText(fields[0]) || !ValidTsvText(fields[1])) {
      return fail("key and value must be printable UTF-8");
    }
    if (!seen.emplace(fields[0]).second) {
      return fail("duplicate key");
    }
    SbdEntry entry{
        .key = std::string(fields[0]),
        .value = std::string(fields[1]),
        .weightQ = 128,
        .flags = static_cast<std::uint8_t>(fields[0] == fields[1] ? 1 : 0),
    };
    if (fields.size() >= 3 && !ParseWeight(fields[2], entry.weightQ)) {
      return fail("weight must be an integer 0-1000");
    }
    if (fields.size() == 4) {
      if (fields[3] == "literal") {
        if (fields[0] != fields[1]) {
          return fail("literal flag requires key == value");
        }
        entry.flags = 1;
      } else if (fields[3] == "0") {
        entry.flags = 0;
      } else {
        return fail("flags must be 'literal' or '0'");
      }
    }
    entries.push_back(std::move(entry));
  }
  if (entries.empty()) {
    error = "no entries";
    return false;
  }
  return true;
}

} // namespace

int main(int argc, char *const *argv) {
  if (argc != 3) {
    std::cerr << "usage: dictc <autocorrect.tsv> <autocorrect.sbd>\n";
    return 2;
  }
  const std::ifstream in(argv[1], std::ios::binary);
  if (!in.is_open()) {
    std::cerr << "dictc: cannot open " << argv[1] << "\n";
    return 1;
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();

  std::vector<SbdEntry> entries;
  std::string error;
  if (!ParseTsv(buffer.str(), entries, error)) {
    std::cerr << "dictc: " << argv[1] << ": " << error << "\n";
    return 1;
  }

  const std::string image = AutoCorrectDictionary::BuildSbd(entries);

  // Round-trip self-test through the runtime loader: every rule must
  // answer exactly, and the size must match, before anything is
  // written to disk.
  AutoCorrectDictionary verify;
  if (!verify.LoadFromSbdBytes(image) || verify.Size() != entries.size()) {
    std::cerr << "dictc: generated image failed to load\n";
    return 1;
  }
  for (const SbdEntry &entry : entries) {
    std::string value;
    if (!verify.Lookup(entry.key, value) || value != entry.value) {
      std::cerr << "dictc: round-trip mismatch for key '" << entry.key << "'\n";
      return 1;
    }
  }

  std::ofstream out(argv[2], std::ios::binary | std::ios::trunc);
  out.write(image.data(), static_cast<std::streamsize>(image.size()));
  if (!out) {
    std::cerr << "dictc: cannot write " << argv[2] << "\n";
    return 1;
  }
  std::cout << "dictc entries=" << entries.size() << " sbd_bytes=" << image.size() << "\n";
  return 0;
}
