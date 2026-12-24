// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "WfstModel.h"

#include "SuggestionEngine.h"
#include "Unicode.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace suborno::engine {
namespace {

constexpr std::size_t kMaxTrainingPairs = 2000000;
constexpr std::string_view kBos = "\x01BOS";
constexpr std::string_view kEos = "\x01EOS";

bool NormalizeRoman(std::string_view input, std::string &output) {
  if (input.empty() || input.size() > 64) {
    return false;
  }
  output.clear();
  for (const char raw : input) {
    char c = raw;
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
    if ((c < 'a' || c > 'z') && c != '\'' && c != '-') {
      return false;
    }
    output.push_back(c);
  }
  return true;
}

bool StartsWith(std::string_view text, std::string_view prefix) {
  return text.starts_with(prefix);
}

// Expected Bangla onsets for common Roman chunks. This is general
// knowledge of how Bangla is romanised, written for this alignment
// cost function; it is a heuristic prior, not a copied table.
const std::map<std::string_view, std::vector<std::string_view>> &ExpectedOnsets() {
  // Intentionally leaked: WFST training runs on a detached background
  // thread (ImeEngine::LoadSuggestionPack) that can outlive main(), and
  // a function-local static table would be destroyed during exit while
  // that thread still reads it (ASan heap-use-after-free, found by the
  // sanitizer CI gate). A leaked immutable table is never destroyed.
  static const auto *table = new std::map<std::string_view, std::vector<std::string_view>>{
      {"chh", {"ছ"}},         {"kh", {"খ"}},
      {"gh", {"ঘ"}},          {"ch", {"চ", "ছ"}},
      {"jh", {"ঝ"}},          {"th", {"থ", "ঠ"}},
      {"dh", {"ধ", "ঢ"}},     {"ph", {"ফ"}},
      {"bh", {"ভ"}},          {"sh", {"শ", "ষ", "স"}},
      {"ng", {"ঙ", "ং"}},     {"ny", {"ঞ", "ন"}},
      {"k", {"ক"}},           {"g", {"গ"}},
      {"c", {"চ", "ক"}},      {"j", {"জ", "য"}},
      {"t", {"ত", "ট"}},      {"d", {"দ", "ড"}},
      {"n", {"ন", "ণ"}},      {"p", {"প"}},
      {"f", {"ফ"}},           {"b", {"ব"}},
      {"v", {"ভ", "ব"}},      {"m", {"ম"}},
      {"r", {"র", "ড়"}},      {"l", {"ল"}},
      {"s", {"স", "শ", "ষ"}}, {"h", {"হ"}},
      {"z", {"জ", "য"}},      {"y", {"য়", "য", "ই"}},
      {"w", {"ও", "উ"}},      {"a", {"আ", "অ"}},
      {"e", {"এ", "ে"}},      {"i", {"ই", "ি", "ঈ", "ী"}},
      {"o", {"ও", "ো", "অ"}}, {"u", {"উ", "ু", "ঊ", "ূ"}},
  };
  return *table;
}

bool IsVowelChunk(std::string_view chunk) {
  return chunk.find_first_not_of("aeiou") == std::string_view::npos;
}

// Cost of aligning one Roman chunk to one Bangla grapheme cluster
// (empty cluster = the chunk is silent, e.g. a doubled letter).
double AlignmentCost(std::string_view chunk, std::string_view cluster) {
  if (cluster.empty()) {
    return chunk.back() == 'h' ? 0.8 : 1.6;
  }
  const auto it = ExpectedOnsets().find(chunk);
  if (it != ExpectedOnsets().end()) {
    for (const std::string_view onset : it->second) {
      if (StartsWith(cluster, onset)) {
        return 0.1;
      }
    }
  }
  // A vowel chunk usually lands inside the previous cluster as a kar
  // sign; when it forms its own cluster the match is still plausible.
  if (IsVowelChunk(chunk)) {
    return 0.9;
  }
  return 1.8;
}

struct JointToken {
  std::string roman;
  std::string bangla;
};

// Minimum-cost alignment of a pair into joint units. Roman chunks are
// 1-3 characters; each chunk emits at most one grapheme cluster, and a
// cluster may also be emitted with no Roman input (insertion).
std::vector<JointToken> Align(std::string_view roman, const std::vector<std::string> &clusters) {
  const std::size_t n = roman.size();
  const std::size_t m = clusters.size();
  const double kInfinity = std::numeric_limits<double>::infinity();
  std::vector<std::vector<double>> cost(n + 1, std::vector<double>(m + 1, kInfinity));
  struct Step {
    std::size_t fromI = 0;
    std::size_t fromJ = 0;
    std::size_t romanLength = 0;
    bool emits = false;
  };
  std::vector<std::vector<Step>> back(n + 1, std::vector<Step>(m + 1));
  cost[0][0] = 0.0;

  for (std::size_t i = 0; i <= n; ++i) {
    for (std::size_t j = 0; j <= m; ++j) {
      if (cost[i][j] == kInfinity) {
        continue;
      }
      const auto relax = [&](std::size_t nextI, std::size_t nextJ, double stepCost,
                             std::size_t romanLength, bool emits) {
        const double total = cost[i][j] + stepCost;
        if (total < cost[nextI][nextJ] - 1e-9) {
          cost[nextI][nextJ] = total;
          back[nextI][nextJ] =
              Step{.fromI = i, .fromJ = j, .romanLength = romanLength, .emits = emits};
        }
      };
      if (j < m) {
        relax(i, j + 1, 2.2, 0, true); // insertion: cluster with no input
      }
      for (std::size_t length = 1; length <= 3 && i + length <= n; ++length) {
        const std::string_view chunk = roman.substr(i, length);
        relax(i + length, j, AlignmentCost(chunk, ""), length, false);
        if (j < m) {
          relax(i + length, j + 1, AlignmentCost(chunk, clusters[j]), length, true);
        }
      }
    }
  }

  std::vector<JointToken> tokens;
  std::size_t i = n;
  std::size_t j = m;
  while (i > 0 || j > 0) {
    const Step step = back[i][j];
    JointToken token;
    token.roman = std::string(roman.substr(step.fromI, step.romanLength));
    if (step.emits) {
      token.bangla = clusters[step.fromJ];
    }
    tokens.push_back(std::move(token));
    i = step.fromI;
    j = step.fromJ;
  }
  std::ranges::reverse(tokens);
  return tokens;
}

std::string TokenKey(const JointToken &token) {
  return token.roman + '\x1f' + token.bangla;
}

} // namespace

bool JointSequenceModel::Train(std::span<const TransliterationPair> pairs) {
  if (pairs.empty() || pairs.size() > kMaxTrainingPairs) {
    return false;
  }

  // Joint-token vocabulary and bigram counts over token sequences
  // padded with BOS/EOS.
  std::vector<JointToken> vocabulary;
  std::unordered_map<std::string, std::size_t> tokenIndex;
  std::unordered_map<std::string, std::unordered_map<std::string, double>> bigramCounts;
  std::unordered_map<std::string, double> unigramCounts;
  double totalTokens = 0.0;

  for (const TransliterationPair &pair : pairs) {
    std::string roman;
    if (!NormalizeRoman(pair.roman, roman) || pair.bangla.empty() || pair.count == 0) {
      return false;
    }
    const std::string bangla = unicode::NormalizeNuktaFormsUtf8(pair.bangla);
    const std::vector<std::string> clusters = unicode::SplitGraphemeClustersUtf8(bangla);
    if (clusters.empty()) {
      return false;
    }
    const std::vector<JointToken> tokens = Align(roman, clusters);
    std::string previous{kBos};
    for (const JointToken &token : tokens) {
      const std::string key = TokenKey(token);
      if (!tokenIndex.contains(key)) {
        tokenIndex.emplace(key, vocabulary.size());
        vocabulary.push_back(token);
      }
      bigramCounts[previous][key] += pair.count;
      unigramCounts[key] += pair.count;
      totalTokens += pair.count;
      previous = key;
    }
    bigramCounts[previous][std::string(kEos)] += pair.count;
    unigramCounts[std::string(kEos)] += pair.count;
    totalTokens += pair.count;
  }

  // Compile to a transducer. State 0 is the BOS context, state 1 is
  // the unigram backoff state, and each joint token also has a context
  // state (the model after emitting that token).
  WeightedTransducer transducer(0);
  const auto contextState = [&](const std::string &context) {
    if (context == kBos) {
      return 0;
    }
    return static_cast<int>(tokenIndex.at(context)) + 2;
  };
  const double vocabularySize = static_cast<double>(vocabulary.size()) + 1.0; // + EOS
  const auto unigramProbability = [&](const std::string &key) {
    const auto it = unigramCounts.find(key);
    const double count = it == unigramCounts.end() ? 0.0 : it->second;
    return (count + 1.0) / (totalTokens + vocabularySize);
  };

  // Backoff (unigram) arcs.
  for (const JointToken &token : vocabulary) {
    const std::string key = TokenKey(token);
    WeightedTransducer::Arc arc;
    arc.from = 1;
    arc.to = contextState(key);
    arc.inputText = token.roman;
    arc.output = token.bangla;
    arc.weight = -std::log(unigramProbability(key));
    transducer.AddArc(std::move(arc));
  }
  transducer.SetFinal(1, -std::log(unigramProbability(std::string(kEos))));

  // Bigram arcs with Witten-Bell smoothing: seen successors share
  // count/(total+distinct); the remaining distinct/(total+distinct)
  // mass is the epsilon backoff arc to the unigram state.
  std::vector<std::string> contexts{std::string(kBos)};
  for (const JointToken &token : vocabulary) {
    contexts.push_back(TokenKey(token));
  }
  for (const std::string &context : contexts) {
    const auto countsIt = bigramCounts.find(context);
    if (countsIt == bigramCounts.end()) {
      continue;
    }
    double total = 0.0;
    for (const auto &[successor, count] : countsIt->second) {
      (void)successor;
      total += count;
    }
    const auto distinct = static_cast<double>(countsIt->second.size());
    const int state = contextState(context);
    for (const auto &[successor, count] : countsIt->second) {
      const double probability = count / (total + distinct);
      if (successor == kEos) {
        transducer.SetFinal(state, -std::log(probability));
        continue;
      }
      const JointToken &token = vocabulary[tokenIndex.at(successor)];
      WeightedTransducer::Arc arc;
      arc.from = state;
      arc.to = contextState(successor);
      arc.inputText = token.roman;
      arc.output = token.bangla;
      arc.weight = -std::log(probability);
      transducer.AddArc(std::move(arc));
    }
    WeightedTransducer::Arc backoff;
    backoff.from = state;
    backoff.to = 1;
    backoff.weight = -std::log(distinct / (total + distinct));
    transducer.AddArc(std::move(backoff));
  }

  transducer.Finalize();
  transducer_ = std::move(transducer);
  jointTokenCount_ = vocabulary.size();
  trainingPairCount_ = pairs.size();
  return true;
}

std::vector<Suggestion> JointSequenceModel::Decode(std::string_view romanInput,
                                                   std::size_t maxResults,
                                                   std::size_t maxExpansions) const {
  std::string roman;
  if (!IsTrained() || !NormalizeRoman(romanInput, roman)) {
    return {};
  }
  return transducer_.DecodeBeam(roman, maxResults, maxExpansions);
}

} // namespace suborno::engine
