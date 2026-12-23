// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Held-out evaluation for the suggestion layer. Not part of CTest: run
// manually against the shipped tables and the committed held-out sets:
//
//   suborno_suggestion_eval resources/suggestion/lexicon.tsv
//       resources/suggestion/nextword.tsv
//       tests/data/suggestion_heldout.tsv tests/data/nextword_heldout.txt
//
// Reports phonetic top-1/top-6 and MRR@6 for the lexicon correction,
// the WFST decoder and the combined ImeEngine candidate list; the
// false-correction rate (a correct rule conversion displaced from
// rank 1); next-word top-1/top-5; per-query latency percentiles; and
// model sizes (TSV vs binary pack). Held-out pairs come from the
// Aksharantar test split (manual AK-* rows) and were never trained on.

#include "ImeEngine.h"
#include "SuggestionEngine.h"
#include "WfstModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <ratio>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string ReadAll(const char *path) {
  const std::ifstream in(path, std::ios::binary);
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

struct Pair {
  std::string roman;
  std::string bangla;
};

std::vector<Pair> ReadPairs(const std::string &tsv) {
  std::vector<Pair> pairs;
  std::istringstream lines(tsv);
  std::string line;
  while (std::getline(lines, line)) {
    const std::size_t first = line.find('\t');
    if (first == std::string::npos) {
      continue;
    }
    const std::size_t second = line.find('\t', first + 1);
    pairs.push_back({
        .roman = line.substr(0, first),
        .bangla = line.substr(first + 1, second == std::string::npos ? second : second - first - 1),
    });
  }
  return pairs;
}

struct Ranking {
  std::size_t total = 0;
  std::size_t top1 = 0;
  std::size_t top6 = 0;
  double reciprocalRankSum = 0.0;

  void Add(const std::vector<std::string> &candidates, const std::string &expected) {
    ++total;
    for (std::size_t i = 0; i < candidates.size() && i < 6; ++i) {
      if (candidates[i] == expected) {
        if (i == 0) {
          ++top1;
        }
        ++top6;
        reciprocalRankSum += 1.0 / static_cast<double>(i + 1);
        return;
      }
    }
  }

  void Print(const char *name) const {
    const auto n = static_cast<double>(total == 0 ? 1 : total);
    std::cout << name << " n=" << total << " top1=" << (100.0 * static_cast<double>(top1) / n)
              << "% top6=" << (100.0 * static_cast<double>(top6) / n)
              << "% mrr@6=" << (reciprocalRankSum / n) << "\n";
  }
};

std::vector<std::string> Texts(const std::vector<suborno::engine::Suggestion> &suggestions) {
  std::vector<std::string> texts;
  texts.reserve(suggestions.size());
  for (const auto &suggestion : suggestions) {
    texts.push_back(suggestion.text);
  }
  return texts;
}

double Percentile(std::vector<double> values, double fraction) {
  if (values.empty()) {
    return 0.0;
  }
  std::ranges::sort(values);
  const std::size_t index =
      static_cast<std::size_t>(std::min(fraction, 1.0) * static_cast<double>(values.size() - 1));
  return values[index];
}

} // namespace

int main(int argc, char *const *argv) {
  if (argc != 5) {
    std::cerr << "usage: eval_suggestion <lexicon.tsv> <nextword.tsv> "
                 "<heldout_pairs.tsv> <heldout_nextword.txt>\n";
    return 2;
  }
  using namespace suborno::engine;
  const std::string lexiconTsv = ReadAll(argv[1]);
  const std::string nextWordTsv = ReadAll(argv[2]);
  const std::vector<Pair> heldout = ReadPairs(ReadAll(argv[3]));
  const std::string heldoutSentences = ReadAll(argv[4]);
  if (lexiconTsv.empty() || heldout.empty()) {
    std::cerr << "empty lexicon or held-out set\n";
    return 2;
  }

  ImeEngine ime;
  const auto loadStart = std::chrono::steady_clock::now();
  if (!ime.LoadSuggestionData(lexiconTsv, nextWordTsv)) {
    std::cerr << "suggestion data failed to load\n";
    return 1;
  }
  const double loadMs =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - loadStart)
          .count();
  const SuggestionEngine &suggestion = *ime.Suggestions();
  std::cout << "lexicon_entries=" << suggestion.LexiconSize()
            << " bigram_contexts=" << suggestion.BigramContextCount()
            << " trigram_contexts=" << suggestion.TrigramContextCount()
            << " wfst_joint_tokens=" << ime.Wfst().JointTokenCount()
            << " wfst_arcs=" << ime.Wfst().Transducer().ArcCount() << " load_ms=" << loadMs << "\n";
  const std::string pack = suggestion.SerializeLexiconPack();
  std::cout << "model_size lexicon_tsv_bytes=" << lexiconTsv.size()
            << " lexicon_pack_bytes=" << pack.size() << " nextword_tsv_bytes=" << nextWordTsv.size()
            << "\n";
  SuggestionEngine roundTrip;
  std::cout << "pack_roundtrip="
            << (roundTrip.LoadLexiconPack(pack) &&
                        roundTrip.LexiconSize() == suggestion.LexiconSize()
                    ? "ok"
                    : "FAIL")
            << "\n";

  Ranking lexiconRanking;
  Ranking wfstRanking;
  Ranking combinedRanking;
  std::size_t falseCorrections = 0;
  std::size_t correctConversions = 0;
  std::vector<double> queryMicros;
  std::vector<double> correctMicros;
  std::vector<double> wfstMicros;
  queryMicros.reserve(heldout.size());
  for (const Pair &pair : heldout) {
    const auto start = std::chrono::steady_clock::now();
    lexiconRanking.Add(Texts(suggestion.Correct(pair.roman, 6)), pair.bangla);
    const auto mid = std::chrono::steady_clock::now();
    wfstRanking.Add(Texts(ime.Wfst().Decode(pair.roman, 6)), pair.bangla);
    const auto end = std::chrono::steady_clock::now();
    correctMicros.push_back(std::chrono::duration<double, std::micro>(mid - start).count());
    wfstMicros.push_back(std::chrono::duration<double, std::micro>(end - mid).count());
    queryMicros.push_back(std::chrono::duration<double, std::micro>(end - start).count());

    for (const char c : pair.roman) {
      ime.ProcessChar(c);
    }
    const std::vector<std::string> candidates = ime.BuildCandidates();
    ime.ProcessCancel();
    combinedRanking.Add(candidates, pair.bangla);
    // False correction: the rule conversion was already the expected
    // word, but something else took rank 1.
    if (ime.ConvertString(pair.roman, true) == pair.bangla) {
      ++correctConversions;
      if (candidates.empty() || candidates.front() != pair.bangla) {
        ++falseCorrections;
      }
    }
  }
  lexiconRanking.Print("lexicon_correct");
  wfstRanking.Print("wfst_decode");
  combinedRanking.Print("combined_candidates");
  std::cout << "false_correction displaced=" << falseCorrections
            << " of_correct=" << correctConversions << " rate="
            << (correctConversions == 0 ? 0.0
                                        : 100.0 * static_cast<double>(falseCorrections) /
                                              static_cast<double>(correctConversions))
            << "%\n";
  std::cout << "correct_latency_us p50=" << Percentile(correctMicros, 0.50)
            << " p95=" << Percentile(correctMicros, 0.95) << "\n";
  std::cout << "wfst_latency_us p50=" << Percentile(wfstMicros, 0.50)
            << " p95=" << Percentile(wfstMicros, 0.95) << "\n";
  std::cout << "query_latency_us p50=" << Percentile(queryMicros, 0.50)
            << " p95=" << Percentile(queryMicros, 0.95) << " p99=" << Percentile(queryMicros, 0.99)
            << "\n";

  Ranking nextWordRanking;
  std::istringstream sentenceLines(heldoutSentences);
  std::string sentence;
  while (std::getline(sentenceLines, sentence)) {
    std::vector<std::string> tokens;
    std::istringstream words(sentence);
    std::string word;
    while (words >> word) {
      tokens.push_back(word);
    }
    for (std::size_t i = 1; i < tokens.size(); ++i) {
      const std::vector<std::string> predicted =
          i >= 2 ? Texts(suggestion.PredictNext(tokens[i - 2], tokens[i - 1], 5))
                 : Texts(suggestion.PredictNext(tokens[i - 1], 5));
      ++nextWordRanking.total;
      for (std::size_t rank = 0; rank < predicted.size(); ++rank) {
        if (predicted[rank] == tokens[i]) {
          if (rank == 0) {
            ++nextWordRanking.top1;
          }
          ++nextWordRanking.top6;
          nextWordRanking.reciprocalRankSum += 1.0 / static_cast<double>(rank + 1);
          break;
        }
      }
    }
  }
  nextWordRanking.Print("nextword_top1_top5");
  return 0;
}
