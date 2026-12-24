// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Auto-correct dictionary format benchmark: ac.json (parse + hash map)
// vs ac.tsv (parse + hash map) vs SUBAC001 pack (double-array trie +
// front-coded pool) vs sorted .sbd (dictc image, binary search over
// sorted records, no parse). Also scales the comparison to
// the full suggestion lexicon so the numbers are not only about 386
// rules.
//
//   suborno_bench_ac_dictionary resources/dictionaries/ac.json
//       resources/dictionaries/ac.tsv resources/suggestion/lexicon.tsv
//
// Prints one `BENCH key=value` line per measurement. Indicative Linux
// numbers, not a Windows latency claim.

#include "Dictionary.h"

#include <chrono>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

using suborno::engine::AutoCorrectDictionary;
using Clock = std::chrono::steady_clock;

std::string ReadFile(const char *path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

template <typename Fn> double TimeNsPerOp(std::size_t ops, Fn &&fn) {
  const auto start = Clock::now();
  std::forward<Fn>(fn)();
  const auto elapsed = Clock::now() - start;
  return static_cast<double>(
             std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()) /
         static_cast<double>(ops);
}

void Report(const char *name, const std::string &bytes, AutoCorrectDictionary &dictionary,
            const std::vector<std::string> &keys,
            int binaryKind) { // 0 text, 1 SUBAC001 pack, 2 sorted .sbd
  constexpr std::size_t kLoadRounds = 200;
  const double loadNs = TimeNsPerOp(kLoadRounds, [&] {
    for (std::size_t i = 0; i < kLoadRounds; ++i) {
      AutoCorrectDictionary fresh;
      if (binaryKind == 1) {
        fresh.LoadFromPackBytes(bytes);
      } else if (binaryKind == 2) {
        fresh.LoadFromSbdBytes(bytes);
      } else if (bytes.starts_with('{')) {
        fresh.LoadFromJsonString(bytes);
      } else {
        fresh.LoadFromTsvString(bytes);
      }
    }
  });
  constexpr std::size_t kLookupRounds = 200000;
  std::size_t hits = 0;
  std::string value;
  const double lookupNs = TimeNsPerOp(kLookupRounds, [&] {
    for (std::size_t i = 0; i < kLookupRounds; ++i) {
      if (dictionary.Lookup(keys[i % keys.size()], value)) {
        ++hits;
      }
    }
  });
  constexpr std::size_t kPrefixRounds = 20000;
  std::size_t found = 0;
  const double prefixNs = TimeNsPerOp(kPrefixRounds, [&] {
    for (std::size_t i = 0; i < kPrefixRounds; ++i) {
      const std::string &key = keys[i % keys.size()];
      found += dictionary.FindKeysWithPrefix(key.substr(0, 3), 6).size();
    }
  });
  std::cout << "BENCH format=" << name << " bytes=" << bytes.size()
            << " entries=" << dictionary.Size() << " load_us=" << loadNs / 1000.0
            << " lookup_ns=" << lookupNs << " prefix3_ns=" << prefixNs << " hits=" << hits
            << " prefix_found=" << found << '\n';
}

} // namespace

int main(int argc, char *const *argv) {
  if (argc != 4) {
    std::cerr << "usage: bench_ac_dictionary <ac.json> <ac.tsv> <lexicon.tsv>\n";
    return 2;
  }
  const std::string json = ReadFile(argv[1]);
  const std::string tsv = ReadFile(argv[2]);
  const std::string lexiconTsv = ReadFile(argv[3]);
  if (json.empty() || tsv.empty() || lexiconTsv.empty()) {
    std::cerr << "input file missing or empty\n";
    return 2;
  }

  AutoCorrectDictionary fromJson;
  AutoCorrectDictionary fromTsv;
  if (!fromJson.LoadFromJsonString(json) || !fromTsv.LoadFromTsvString(tsv) ||
      fromJson.SnapshotEntries() != fromTsv.SnapshotEntries()) {
    std::cerr << "ac.json and ac.tsv disagree\n";
    return 1;
  }
  const std::string pack = AutoCorrectDictionary::BuildPack(fromTsv.SnapshotEntries());
  AutoCorrectDictionary fromPack;
  if (!fromPack.LoadFromPackBytes(pack) ||
      fromPack.SnapshotEntries() != fromJson.SnapshotEntries()) {
    std::cerr << "pack disagrees with ac.json\n";
    return 1;
  }
  std::vector<std::string> keys;
  for (const auto &[key, value] : fromJson.SnapshotEntries()) {
    (void)value;
    keys.push_back(key);
  }
  Report("ac_json", json, fromJson, keys, 0);
  Report("ac_tsv", tsv, fromTsv, keys, 0);
  Report("ac_pack", pack, fromPack, keys, 1);
  const std::string sbd = AutoCorrectDictionary::BuildSbd(fromTsv.SnapshotEntries());
  AutoCorrectDictionary fromSbd;
  if (!fromSbd.LoadFromSbdBytes(sbd) || fromSbd.SnapshotEntries() != fromJson.SnapshotEntries()) {
    std::cerr << "sbd disagrees with ac.json\n";
    return 1;
  }
  Report("ac_sbd", sbd, fromSbd, keys, 2);

  // Scale check: the full suggestion lexicon as a rule table
  // (roman -> bangla, last row wins per key).
  std::unordered_map<std::string, std::string> lexicon;
  std::size_t at = 0;
  while (at < lexiconTsv.size()) {
    const std::size_t newline = lexiconTsv.find('\n', at);
    const std::string_view line(lexiconTsv.data() + at,
                                (newline == std::string::npos ? lexiconTsv.size() : newline) - at);
    at = newline == std::string::npos ? lexiconTsv.size() : newline + 1;
    const std::size_t tab1 = line.find('\t');
    const std::size_t tab2 = tab1 == std::string_view::npos ? tab1 : line.find('\t', tab1 + 1);
    if (tab2 != std::string_view::npos && tab1 > 0) {
      lexicon.insert_or_assign(std::string(line.substr(0, tab1)),
                               std::string(line.substr(tab1 + 1, tab2 - tab1 - 1)));
    }
  }
  std::string lexiconAsTsv;
  std::vector<std::string> lexiconKeys;
  for (const auto &[key, value] : lexicon) {
    lexiconAsTsv += key;
    lexiconAsTsv += '\t';
    lexiconAsTsv += value;
    lexiconAsTsv += '\n';
    lexiconKeys.push_back(key);
  }
  AutoCorrectDictionary lexiconFromTsv;
  lexiconFromTsv.LoadFromTsvString(lexiconAsTsv);
  const std::string lexiconPack = AutoCorrectDictionary::BuildPack(lexicon);
  AutoCorrectDictionary lexiconFromPack;
  if (!lexiconFromPack.LoadFromPackBytes(lexiconPack) ||
      lexiconFromPack.SnapshotEntries() != lexicon) {
    std::cerr << "lexicon pack disagrees\n";
    return 1;
  }
  Report("lexicon_tsv", lexiconAsTsv, lexiconFromTsv, lexiconKeys, 0);
  Report("lexicon_pack", lexiconPack, lexiconFromPack, lexiconKeys, 1);
  const std::string lexiconSbd = AutoCorrectDictionary::BuildSbd(lexicon);
  AutoCorrectDictionary lexiconFromSbd;
  if (!lexiconFromSbd.LoadFromSbdBytes(lexiconSbd) || lexiconFromSbd.SnapshotEntries() != lexicon) {
    std::cerr << "lexicon sbd disagrees\n";
    return 1;
  }
  Report("lexicon_sbd", lexiconSbd, lexiconFromSbd, lexiconKeys, 2);
  return 0;
}
