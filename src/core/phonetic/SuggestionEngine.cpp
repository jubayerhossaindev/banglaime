// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SuggestionEngine.h"

#include "Unicode.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <queue>
#include <set>
#include <tuple>
#include <unordered_set>

namespace suborno::engine {
namespace {

constexpr std::size_t kMaxLexiconEntries = 2000000;
constexpr std::size_t kMaxNextWordRows = 4000000;
constexpr std::size_t kMaxTsvBytes = 64u * 1024u * 1024u;
constexpr std::size_t kMaxPrefixNodesVisited = 20000;

bool IsRomanKeyChar(char c) {
  return (c >= 'a' && c <= 'z') || c == '\'' || c == '-';
}

// Lower-cases ASCII and validates a Roman key. Returns false when the
// key is empty, too long, or holds anything outside [a-z'-].
bool NormalizeRomanKey(std::string_view input, std::string &output) {
  if (input.empty() || input.size() > 64) {
    return false;
  }
  output.clear();
  output.reserve(input.size());
  for (const char raw : input) {
    char c = raw;
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
    if (!IsRomanKeyChar(c)) {
      return false;
    }
    output.push_back(c);
  }
  return true;
}

// Strict UTF-8 validation with no control characters and no spaces, so a
// loaded word is always a single printable token.
bool IsValidWordUtf8(std::string_view text) {
  if (text.empty() || text.size() > 256) {
    return false;
  }
  std::size_t i = 0;
  while (i < text.size()) {
    const auto first = static_cast<unsigned char>(text[i]);
    std::size_t length = 0;
    std::uint32_t codePoint = 0;
    if (first < 0x80) {
      length = 1;
      codePoint = first;
    } else if ((first & 0xE0) == 0xC0) {
      length = 2;
      codePoint = first & 0x1F;
    } else if ((first & 0xF0) == 0xE0) {
      length = 3;
      codePoint = first & 0x0F;
    } else if ((first & 0xF8) == 0xF0) {
      length = 4;
      codePoint = first & 0x07;
    } else {
      return false;
    }
    if (i + length > text.size()) {
      return false;
    }
    for (std::size_t j = 1; j < length; ++j) {
      const auto next = static_cast<unsigned char>(text[i + j]);
      if ((next & 0xC0) != 0x80) {
        return false;
      }
      codePoint = (codePoint << 6) | (next & 0x3F);
    }
    const std::uint32_t minimum = length == 2 ? 0x80 : length == 3 ? 0x800 : 0x10000;
    if (length > 1 && codePoint < minimum) {
      return false; // overlong encoding
    }
    if (codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF) || codePoint <= 0x20 ||
        codePoint == 0x7F) {
      return false;
    }
    i += length;
  }
  return true;
}

bool ParseCount(std::string_view text, std::uint32_t &value) {
  if (text.empty() || text.size() > 10) {
    return false;
  }
  std::uint64_t parsed = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    parsed = parsed * 10 + static_cast<std::uint64_t>(c - '0');
  }
  if (parsed == 0 || parsed > std::numeric_limits<std::uint32_t>::max()) {
    return false;
  }
  value = static_cast<std::uint32_t>(parsed);
  return true;
}

std::vector<std::string_view> SplitTabs(std::string_view line) {
  std::vector<std::string_view> fields;
  std::size_t start = 0;
  while (true) {
    const std::size_t tab = line.find('\t', start);
    if (tab == std::string_view::npos) {
      fields.push_back(line.substr(start));
      return fields;
    }
    fields.push_back(line.substr(start, tab - start));
    start = tab + 1;
  }
}

template <typename Fn> bool ForEachTsvLine(std::string_view tsv, Fn &&fn) {
  if (tsv.size() > kMaxTsvBytes) {
    return false;
  }
  std::size_t start = 0;
  while (start <= tsv.size()) {
    const std::size_t newline = tsv.find('\n', start);
    std::string_view line = tsv.substr(
        start, newline == std::string_view::npos ? std::string_view::npos : newline - start);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (!line.empty() && line.front() != '#') {
      if (!fn(line)) {
        return false;
      }
    }
    if (newline == std::string_view::npos) {
      break;
    }
    start = newline + 1;
  }
  return true;
}

double FrequencyScore(std::uint32_t frequency) {
  return std::log1p(static_cast<double>(frequency));
}

void SortSuggestions(std::vector<Suggestion> &suggestions, std::size_t maxResults) {
  std::sort(suggestions.begin(), suggestions.end(), [](const Suggestion &a, const Suggestion &b) {
    if (a.score != b.score) {
      return a.score > b.score;
    }
    return a.text < b.text;
  });
  std::vector<Suggestion> unique;
  std::unordered_set<std::string> seen;
  for (Suggestion &item : suggestions) {
    if (seen.insert(item.text).second) {
      unique.push_back(std::move(item));
      if (unique.size() >= maxResults) {
        break;
      }
    }
  }
  suggestions = std::move(unique);
}

} // namespace

WeightedTransducer::WeightedTransducer(int startState) : startState_(startState) {}

bool WeightedTransducer::AddArc(Arc arc) {
  if (!std::isfinite(arc.weight) || arc.weight < 0.0) {
    return false;
  }
  const unsigned char firstByte = arc.inputText.empty()
                                      ? static_cast<unsigned char>(arc.input)
                                      : static_cast<unsigned char>(arc.inputText.front());
  const std::uint64_t key =
      (static_cast<std::uint64_t>(static_cast<std::uint32_t>(arc.from)) << 8) | firstByte;
  arcsByFromInput_[key].push_back(arcs_.size());
  arcs_.push_back(std::move(arc));
  return true;
}

bool WeightedTransducer::SetFinal(int state, double weight) {
  if (!std::isfinite(weight) || weight < 0.0) {
    return false;
  }
  finalWeights_[state] = weight;
  return true;
}

std::vector<Suggestion> WeightedTransducer::Decode(std::string_view input, std::size_t maxResults,
                                                   std::size_t maxExpansions) const {
  std::vector<Suggestion> results;
  if (maxResults == 0 || maxExpansions == 0) {
    return results;
  }

  struct Path {
    double cost;
    std::size_t position;
    int state;
    std::string output;
    bool operator>(const Path &other) const {
      return std::tie(cost, position, state, output) >
             std::tie(other.cost, other.position, other.state, other.output);
    }
  };

  std::priority_queue<Path, std::vector<Path>, std::greater<Path>> queue;
  queue.push(Path{0.0, 0, startState_, {}});
  // Bound re-visits of the same (position, state) so epsilon cycles and
  // highly ambiguous models terminate; keep enough visits for n-best.
  const std::size_t visitCap = maxResults + 4;
  std::unordered_map<std::uint64_t, std::size_t> visits;
  std::unordered_set<std::string> emitted;
  std::size_t expansions = 0;

  while (!queue.empty() && expansions < maxExpansions && results.size() < maxResults) {
    Path path = queue.top();
    queue.pop();
    ++expansions;

    const auto visitKey =
        (static_cast<std::uint64_t>(path.position) << 32) ^ static_cast<std::uint32_t>(path.state);
    if (++visits[visitKey] > visitCap) {
      continue;
    }

    if (path.position == input.size()) {
      const auto finalIt = finalWeights_.find(path.state);
      if (finalIt != finalWeights_.end() && !path.output.empty() &&
          emitted.insert(path.output).second) {
        results.push_back(Suggestion{path.output, -(path.cost + finalIt->second)});
      }
    }

    const auto tryArcs = [&](unsigned char firstByte) {
      const std::uint64_t key =
          (static_cast<std::uint64_t>(static_cast<std::uint32_t>(path.state)) << 8) | firstByte;
      const auto arcsIt = arcsByFromInput_.find(key);
      if (arcsIt == arcsByFromInput_.end()) {
        return;
      }
      for (const std::size_t arcIndex : arcsIt->second) {
        const Arc &arc = arcs_[arcIndex];
        if (!arc.inputText.empty()) {
          if (input.substr(path.position, arc.inputText.size()) == arc.inputText) {
            queue.push(Path{path.cost + arc.weight, path.position + arc.inputText.size(), arc.to,
                            path.output + arc.output});
          }
        } else if (arc.input == '\0') {
          queue.push(Path{path.cost + arc.weight, path.position, arc.to, path.output + arc.output});
        } else if (path.position < input.size() && input[path.position] == arc.input) {
          queue.push(
              Path{path.cost + arc.weight, path.position + 1, arc.to, path.output + arc.output});
        }
      }
    };
    tryArcs(0);
    if (path.position < input.size()) {
      tryArcs(static_cast<unsigned char>(input[path.position]));
    }
  }
  return results;
}

bool SuggestionEngine::LoadLexiconTsv(std::string_view tsv) {
  std::vector<LexiconEntry> parsed;
  const bool ok = ForEachTsvLine(tsv, [&](std::string_view line) {
    const std::vector<std::string_view> fields = SplitTabs(line);
    if (fields.size() < 2 || fields.size() > 3 || parsed.size() >= kMaxLexiconEntries) {
      return false;
    }
    LexiconEntry entry;
    if (!NormalizeRomanKey(fields[0], entry.roman) || !IsValidWordUtf8(fields[1])) {
      return false;
    }
    entry.bangla = unicode::NormalizeNuktaFormsUtf8(fields[1]);
    if (fields.size() == 3 && !ParseCount(fields[2], entry.frequency)) {
      return false;
    }
    parsed.push_back(std::move(entry));
    return true;
  });
  if (!ok) {
    return false;
  }

  std::unique_lock lock(gate_);
  entries_.clear();
  entryScores_.clear();
  trie_.assign(1, TrieNode{});
  entryIndex_.clear();
  for (LexiconEntry &entry : parsed) {
    InsertEntryLocked(std::move(entry));
  }
  return true;
}

bool SuggestionEngine::LoadNextWordTsv(std::string_view tsv) {
  NextWordTable bigrams;
  NextWordTable trigrams;
  std::size_t rows = 0;
  const bool ok = ForEachTsvLine(tsv, [&](std::string_view line) {
    const std::vector<std::string_view> fields = SplitTabs(line);
    if ((fields.size() != 3 && fields.size() != 4) || ++rows > kMaxNextWordRows) {
      return false;
    }
    std::uint32_t count = 0;
    if (!ParseCount(fields.back(), count)) {
      return false;
    }
    for (std::size_t i = 0; i + 2 < fields.size(); ++i) {
      if (!IsValidWordUtf8(fields[i])) {
        return false;
      }
    }
    const std::string next = unicode::NormalizeNuktaFormsUtf8(fields[fields.size() - 2]);
    if (!IsValidWordUtf8(next)) {
      return false;
    }
    if (fields.size() == 3) {
      const std::string context = unicode::NormalizeNuktaFormsUtf8(fields[0]);
      bigrams.rows[context].emplace_back(next, count);
      bigrams.totals[context] += count;
    } else {
      const std::string context = unicode::NormalizeNuktaFormsUtf8(fields[0]) + '\x1f' +
                                  unicode::NormalizeNuktaFormsUtf8(fields[1]);
      trigrams.rows[context].emplace_back(next, count);
      trigrams.totals[context] += count;
    }
    return true;
  });
  if (!ok) {
    return false;
  }

  std::unique_lock lock(gate_);
  bigrams_ = std::move(bigrams);
  trigrams_ = std::move(trigrams);
  return true;
}

bool SuggestionEngine::AddLexiconEntry(LexiconEntry entry) {
  std::string roman;
  if (!NormalizeRomanKey(entry.roman, roman) || !IsValidWordUtf8(entry.bangla) ||
      entry.frequency == 0) {
    return false;
  }
  entry.roman = std::move(roman);
  entry.bangla = unicode::NormalizeNuktaFormsUtf8(entry.bangla);
  std::unique_lock lock(gate_);
  if (entries_.size() >= kMaxLexiconEntries &&
      entryIndex_.find(entry.roman + '\x1f' + entry.bangla) == entryIndex_.end()) {
    return false;
  }
  InsertEntryLocked(std::move(entry));
  return true;
}

void SuggestionEngine::InsertEntryLocked(LexiconEntry entry) {
  const std::string indexKey = entry.roman + '\x1f' + entry.bangla;
  const auto existing = entryIndex_.find(indexKey);
  if (existing != entryIndex_.end()) {
    std::uint32_t &frequency = entries_[existing->second].frequency;
    const std::uint64_t sum = static_cast<std::uint64_t>(frequency) + entry.frequency;
    frequency = static_cast<std::uint32_t>(
        std::min<std::uint64_t>(sum, std::numeric_limits<std::uint32_t>::max()));
    entryScores_[existing->second] = FrequencyScore(frequency);
    int node = 0;
    trie_[0].subtreeBestScore = std::max(trie_[0].subtreeBestScore, entryScores_[existing->second]);
    for (const char c : entry.roman) {
      for (const auto &[childChar, childNode] : trie_[static_cast<std::size_t>(node)].children) {
        if (childChar == c) {
          node = childNode;
          break;
        }
      }
      TrieNode &current = trie_[static_cast<std::size_t>(node)];
      current.subtreeBestScore = std::max(current.subtreeBestScore, entryScores_[existing->second]);
    }
    return;
  }

  const std::size_t entryIndex = entries_.size();
  entryIndex_.emplace(indexKey, entryIndex);

  int node = 0;
  std::vector<int> path{0};
  for (const char c : entry.roman) {
    int next = -1;
    for (const auto &[childChar, childNode] : trie_[static_cast<std::size_t>(node)].children) {
      if (childChar == c) {
        next = childNode;
        break;
      }
    }
    if (next < 0) {
      next = static_cast<int>(trie_.size());
      trie_[static_cast<std::size_t>(node)].children.emplace_back(c, next);
      trie_.emplace_back();
    }
    node = next;
    path.push_back(node);
  }
  trie_[static_cast<std::size_t>(node)].entries.push_back(entryIndex);
  const double score = FrequencyScore(entry.frequency);
  entryScores_.push_back(score);
  for (const int pathNode : path) {
    TrieNode &current = trie_[static_cast<std::size_t>(pathNode)];
    current.subtreeBestScore = std::max(current.subtreeBestScore, score);
  }
  entries_.push_back(std::move(entry));
}

const SuggestionEngine::TrieNode *
SuggestionEngine::FindNodeLocked(std::string_view romanKey) const {
  int node = 0;
  for (const char c : romanKey) {
    int next = -1;
    for (const auto &[childChar, childNode] : trie_[static_cast<std::size_t>(node)].children) {
      if (childChar == c) {
        next = childNode;
        break;
      }
    }
    if (next < 0) {
      return nullptr;
    }
    node = next;
  }
  return &trie_[static_cast<std::size_t>(node)];
}

std::vector<Suggestion> SuggestionEngine::Complete(std::string_view romanPrefix,
                                                   std::size_t maxResults) const {
  std::vector<Suggestion> results;
  std::string prefix;
  if (maxResults == 0 || !NormalizeRomanKey(romanPrefix, prefix)) {
    return results;
  }

  std::shared_lock lock(gate_);
  const TrieNode *start = FindNodeLocked(prefix);
  if (start == nullptr) {
    return results;
  }

  // Depth-first over the subtree, bounded so a one-letter prefix over a
  // huge lexicon cannot stall a keystroke. Only a small candidate pool
  // is kept (best scores win), so cost stays flat as the lexicon grows.
  // Exact matches get a bonus so the typed word itself outranks its own
  // longer completions.
  const std::size_t poolSize = maxResults * 8;
  struct WorstFirst {
    bool operator()(const Suggestion &a, const Suggestion &b) const {
      if (a.score != b.score) {
        return a.score > b.score;
      }
      return a.text < b.text;
    }
  };
  std::priority_queue<Suggestion, std::vector<Suggestion>, WorstFirst> pool;

  struct FrontierNode {
    double bestPossible;
    const TrieNode *node;
    bool exactLevel;
    bool operator<(const FrontierNode &other) const {
      return bestPossible < other.bestPossible;
    }
  };
  std::priority_queue<FrontierNode> frontier;
  frontier.push(FrontierNode{1000.0 + start->subtreeBestScore, start, true});
  std::size_t visited = 0;
  while (!frontier.empty() && visited < kMaxPrefixNodesVisited) {
    const FrontierNode current = frontier.top();
    if (pool.size() >= poolSize && current.bestPossible <= pool.top().score) {
      break; // nothing unexplored can beat the pool's worst entry
    }
    frontier.pop();
    ++visited;
    for (const std::size_t entryIndex : current.node->entries) {
      const double score = (current.exactLevel ? 1000.0 : 0.0) + entryScores_[entryIndex];
      if (pool.size() < poolSize) {
        pool.push(Suggestion{entries_[entryIndex].bangla, score});
      } else if (score > pool.top().score) {
        pool.pop();
        pool.push(Suggestion{entries_[entryIndex].bangla, score});
      }
    }
    for (const auto &[childChar, childNode] : current.node->children) {
      (void)childChar;
      const TrieNode *child = &trie_[static_cast<std::size_t>(childNode)];
      frontier.push(FrontierNode{child->subtreeBestScore, child, false});
    }
  }
  while (!pool.empty()) {
    results.push_back(pool.top());
    pool.pop();
  }
  SortSuggestions(results, maxResults);
  return results;
}

std::vector<Suggestion> SuggestionEngine::Correct(std::string_view romanInput,
                                                  std::size_t maxResults) const {
  std::vector<Suggestion> results;
  std::string input;
  if (maxResults == 0 || !NormalizeRomanKey(romanInput, input)) {
    return results;
  }

  // Candidate Roman keys with their edit cost. Exact = 0, spelling
  // equivalences are cheap, generic one-edit neighbours cost 1.
  std::unordered_map<std::string, double> variants;
  const auto addVariant = [&variants](std::string key, double cost) {
    if (key.empty() || key.size() > 64) {
      return;
    }
    const auto it = variants.find(key);
    if (it == variants.end() || cost < it->second) {
      variants[std::move(key)] = cost;
    }
  };
  addVariant(input, 0.0);

  static constexpr std::pair<std::string_view, std::string_view> kEquivalences[] = {
      {"ph", "f"}, {"f", "ph"}, {"sh", "s"}, {"s", "sh"}, {"ch", "c"}, {"c", "ch"}, {"kh", "k"},
      {"gh", "g"}, {"jh", "j"}, {"th", "t"}, {"dh", "d"}, {"bh", "v"}, {"v", "b"},  {"z", "j"},
      {"oo", "u"}, {"u", "oo"}, {"ee", "i"}, {"i", "ee"}, {"aa", "a"}, {"a", "aa"},
  };
  for (const auto &[from, to] : kEquivalences) {
    std::size_t pos = 0;
    while ((pos = input.find(from, pos)) != std::string::npos) {
      std::string variant = input;
      variant.replace(pos, from.size(), to);
      addVariant(variant, 0.35);
      ++pos;
    }
  }

  for (std::size_t i = 0; i < input.size(); ++i) {
    std::string deleted = input;
    deleted.erase(i, 1);
    addVariant(deleted, 1.0);
    if (i + 1 < input.size() && input[i] != input[i + 1]) {
      std::string swapped = input;
      std::swap(swapped[i], swapped[i + 1]);
      addVariant(swapped, 0.8);
    }
    for (char c = 'a'; c <= 'z'; ++c) {
      if (c != input[i]) {
        std::string replaced = input;
        replaced[i] = c;
        addVariant(replaced, 1.0);
      }
    }
  }
  for (std::size_t i = 0; i <= input.size(); ++i) {
    for (char c = 'a'; c <= 'z'; ++c) {
      std::string inserted = input;
      inserted.insert(i, 1, c);
      addVariant(inserted, 1.0);
    }
  }

  std::shared_lock lock(gate_);
  for (const auto &[key, cost] : variants) {
    const TrieNode *node = FindNodeLocked(key);
    if (node == nullptr) {
      continue;
    }
    for (const std::size_t entryIndex : node->entries) {
      const LexiconEntry &entry = entries_[entryIndex];
      const double exactBonus = cost == 0.0 ? 1000.0 : 0.0;
      results.push_back(Suggestion{entry.bangla, exactBonus + entryScores_[entryIndex] - cost});
    }
  }
  SortSuggestions(results, maxResults);
  return results;
}

std::vector<Suggestion> SuggestionEngine::PredictNext(std::string_view previousWord,
                                                      std::size_t maxResults) const {
  std::vector<Suggestion> results;
  if (maxResults == 0 || !IsValidWordUtf8(previousWord)) {
    return results;
  }
  const std::string context = unicode::NormalizeNuktaFormsUtf8(previousWord);
  std::shared_lock lock(gate_);
  const auto it = bigrams_.rows.find(context);
  if (it == bigrams_.rows.end()) {
    return results;
  }
  const double total = static_cast<double>(bigrams_.totals.at(context));
  for (const auto &[word, count] : it->second) {
    results.push_back(Suggestion{word, std::log(static_cast<double>(count) / total)});
  }
  SortSuggestions(results, maxResults);
  return results;
}

std::vector<Suggestion> SuggestionEngine::PredictNext(std::string_view previousWord2,
                                                      std::string_view previousWord,
                                                      std::size_t maxResults) const {
  std::vector<Suggestion> results;
  if (maxResults == 0 || !IsValidWordUtf8(previousWord2) || !IsValidWordUtf8(previousWord)) {
    return results;
  }
  const std::string context = unicode::NormalizeNuktaFormsUtf8(previousWord2) + '\x1f' +
                              unicode::NormalizeNuktaFormsUtf8(previousWord);
  {
    std::shared_lock lock(gate_);
    const auto it = trigrams_.rows.find(context);
    if (it != trigrams_.rows.end()) {
      const double total = static_cast<double>(trigrams_.totals.at(context));
      for (const auto &[word, count] : it->second) {
        // Trigram evidence outranks any bigram backoff candidate.
        results.push_back(Suggestion{word, 1000.0 + std::log(static_cast<double>(count) / total)});
      }
    }
  }
  if (results.size() < maxResults) {
    for (Suggestion &backoff : PredictNext(previousWord, maxResults)) {
      results.push_back(std::move(backoff));
    }
  }
  SortSuggestions(results, maxResults);
  return results;
}

WeightedTransducer SuggestionEngine::BuildTransducer() const {
  std::shared_lock lock(gate_);
  WeightedTransducer transducer(0);
  if (entries_.empty()) {
    return transducer;
  }
  std::uint32_t maxFrequency = 1;
  for (const LexiconEntry &entry : entries_) {
    maxFrequency = std::max(maxFrequency, entry.frequency);
  }
  const double maxScore = FrequencyScore(maxFrequency);

  // One state per trie node; the arc into a terminal node emits the
  // Bangla word. Several entries can share a Roman key, so terminal
  // emission uses a dedicated final state per entry.
  int nextState = static_cast<int>(trie_.size());
  for (std::size_t nodeIndex = 0; nodeIndex < trie_.size(); ++nodeIndex) {
    for (const auto &[childChar, childNode] : trie_[nodeIndex].children) {
      transducer.AddArc(
          WeightedTransducer::Arc{static_cast<int>(nodeIndex), childNode, childChar, {}, 0.0, {}});
    }
    for (const std::size_t entryIndex : trie_[nodeIndex].entries) {
      const LexiconEntry &entry = entries_[entryIndex];
      const int finalState = nextState++;
      transducer.AddArc(WeightedTransducer::Arc{
          static_cast<int>(nodeIndex), finalState, '\0', entry.bangla, 0.0, {}});
      transducer.SetFinal(finalState, maxScore - FrequencyScore(entry.frequency));
    }
  }
  return transducer;
}

std::size_t SuggestionEngine::LexiconSize() const {
  std::shared_lock lock(gate_);
  return entries_.size();
}

std::size_t SuggestionEngine::BigramContextCount() const {
  std::shared_lock lock(gate_);
  return bigrams_.rows.size();
}

std::size_t SuggestionEngine::TrigramContextCount() const {
  std::shared_lock lock(gate_);
  return trigrams_.rows.size();
}

} // namespace suborno::engine
