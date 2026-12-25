// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Auto-correct dictionary format benchmark: autocorrect.tsv (parse + hash
// map) vs SUBAC001 pack (double-array trie + front-coded pool) vs
// sorted .sbd (dictc image, binary search over sorted records, no
// parse), at the shipped 386-rule size and scaled to the full
// suggestion lexicon. Reports p50/p95/p99 (batched warm samples)
// for load, exact lookup and prefix top-6, plus size and RSS.
//
//   suborno_bench_autocorrect_dictionary resources/dictionaries/autocorrect.tsv
//       resources/suggestion/lexicon.tsv [generated/autocorrect.sbd]
//
// The optional .sbd path also measures the shipped load path:
// memory-mapping the file (LoadFromFile), not copying bytes.
// Indicative numbers on the machine that ran it; never a Windows
// or user-PC latency claim.

#include "Dictionary.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

using suborno::engine::AutoCorrectDictionary;
using Clock = std::chrono::steady_clock;

std::string ReadFile(const char *path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

std::uint64_t RssKb() {
#ifdef __linux__
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with("VmHWM:")) {
      return std::stoull(line.substr(6));
    }
  }
#endif
  return 0;
}

struct Percentiles {
  double p50 = 0;
  double p95 = 0;
  double p99 = 0;
};

// Batched samples: per-operation nanosecond percentiles across the
// batch means, so clock overhead stays far below the operation.
Percentiles Measure(std::size_t samples, std::size_t batch,
                    const std::function<void(std::size_t)> &fn) {
  std::vector<double> means;
  means.reserve(samples);
  for (std::size_t sample = 0; sample < samples; ++sample) {
    const auto start = Clock::now();
    fn(batch);
    const auto elapsed = Clock::now() - start;
    means.push_back(
        static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()) /
        static_cast<double>(batch));
  }
  std::ranges::sort(means);
  const auto at = [&means](double fraction) {
    return means[static_cast<std::size_t>(fraction * static_cast<double>(means.size() - 1))];
  };
  return {.p50 = at(0.50), .p95 = at(0.95), .p99 = at(0.99)};
}

void Report(const char *name, const std::string &bytes, AutoCorrectDictionary &dictionary,
            const std::vector<std::string> &keys,
            int binaryKind) { // 0 tsv text, 1 SUBAC001 pack, 2 sorted .sbd
  const Percentiles load = Measure(100, 1, [&](std::size_t) {
    AutoCorrectDictionary fresh;
    if (binaryKind == 1) {
      fresh.LoadFromPackBytes(bytes);
    } else if (binaryKind == 2) {
      fresh.LoadFromSbdBytes(bytes);
    } else {
      fresh.LoadFromTsvString(bytes);
    }
  });
  std::size_t cursor = 0;
  std::size_t hits = 0;
  std::string value;
  const Percentiles lookup = Measure(200, 1000, [&](std::size_t batch) {
    for (std::size_t i = 0; i < batch; ++i) {
      if (dictionary.Lookup(keys[cursor++ % keys.size()], value)) {
        ++hits;
      }
    }
  });
  std::size_t found = 0;
  const Percentiles prefix = Measure(200, 100, [&](std::size_t batch) {
    for (std::size_t i = 0; i < batch; ++i) {
      const std::string &key = keys[cursor++ % keys.size()];
      found += dictionary.FindKeysWithPrefix(key.substr(0, 3), 6).size();
    }
  });
  std::cout << "BENCH format=" << name << " bytes=" << bytes.size()
            << " entries=" << dictionary.Size() << " load_us_p50=" << load.p50 / 1000.0
            << " load_us_p95=" << load.p95 / 1000.0 << " load_us_p99=" << load.p99 / 1000.0
            << " lookup_ns_p50=" << lookup.p50 << " lookup_ns_p95=" << lookup.p95
            << " lookup_ns_p99=" << lookup.p99 << " prefix3_top6_ns_p50=" << prefix.p50
            << " prefix3_top6_ns_p95=" << prefix.p95 << " prefix3_top6_ns_p99=" << prefix.p99
            << " hits=" << hits << " prefix_found=" << found << " rss_hwm_kb=" << RssKb() << '\n';
}

} // namespace

int main(int argc, char *const *argv) {
  if (argc < 3 || argc > 4) {
    std::cerr << "usage: bench_autocorrect_dictionary <autocorrect.tsv> <lexicon.tsv> "
                 "[autocorrect.sbd]\n";
    return 2;
  }
  const std::string tsv = ReadFile(argv[1]);
  const std::string lexiconTsv = ReadFile(argv[2]);
  if (tsv.empty() || lexiconTsv.empty()) {
    std::cerr << "input file missing or empty\n";
    return 2;
  }

  AutoCorrectDictionary fromTsv;
  if (!fromTsv.LoadFromTsvString(tsv)) {
    std::cerr << "autocorrect.tsv does not load\n";
    return 1;
  }
  const std::string pack = AutoCorrectDictionary::BuildPack(fromTsv.SnapshotEntries());
  AutoCorrectDictionary fromPack;
  if (!fromPack.LoadFromPackBytes(pack) ||
      fromPack.SnapshotEntries() != fromTsv.SnapshotEntries()) {
    std::cerr << "pack disagrees with autocorrect.tsv\n";
    return 1;
  }
  std::vector<std::string> keys;
  for (const auto &[key, value] : fromTsv.SnapshotEntries()) {
    (void)value;
    keys.push_back(key);
  }
  std::ranges::sort(keys);
  Report("autocorrect_tsv", tsv, fromTsv, keys, 0);
  Report("autocorrect_pack", pack, fromPack, keys, 1);
  const std::string sbd = AutoCorrectDictionary::BuildSbd(fromTsv.SnapshotEntries());
  AutoCorrectDictionary fromSbd;
  if (!fromSbd.LoadFromSbdBytes(sbd) || fromSbd.SnapshotEntries() != fromTsv.SnapshotEntries()) {
    std::cerr << "sbd disagrees with autocorrect.tsv\n";
    return 1;
  }
  Report("autocorrect_sbd", sbd, fromSbd, keys, 2);

  if (argc == 4) {
    // Shipped path: mmap the generated image, no byte copy.
    const Percentiles mmapLoad = Measure(100, 1, [&](std::size_t) {
      AutoCorrectDictionary fresh;
      fresh.LoadFromFile(argv[3]);
    });
    AutoCorrectDictionary mapped;
    if (!mapped.LoadFromFile(argv[3]) || mapped.SnapshotEntries() != fromTsv.SnapshotEntries()) {
      std::cerr << "mapped sbd disagrees with autocorrect.tsv\n";
      return 1;
    }
    std::cout << "BENCH format=autocorrect_sbd_mmap bytes=" << ReadFile(argv[3]).size()
              << " entries=" << mapped.Size() << " load_us_p50=" << mmapLoad.p50 / 1000.0
              << " load_us_p95=" << mmapLoad.p95 / 1000.0
              << " load_us_p99=" << mmapLoad.p99 / 1000.0 << " rss_hwm_kb=" << RssKb() << '\n';
  }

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
  std::ranges::sort(lexiconKeys);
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
