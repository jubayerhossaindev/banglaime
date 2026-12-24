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
// empty key/value, a key over 64 bytes, and malformed weight/flags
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
    if (fields[1].empty()) {
      return fail("value must not be empty");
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
