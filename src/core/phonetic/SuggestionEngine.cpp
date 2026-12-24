// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SuggestionEngine.h"

#include "Unicode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <queue>
#include <ranges>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace suborno::engine {
namespace {

constexpr std::size_t kMaxLexiconEntries = 2000000;
constexpr std::size_t kMaxNextWordRows = 4000000;
constexpr std::size_t kMaxTsvBytes = 64ULL * 1024ULL * 1024ULL;
// Binary packs get twice the text budget: the fixed-width sections
// (nodes, terminals, entries) are denser than TSV but a full-size
// lexicon legitimately exceeds its own TSV. The cap is checked
// before any copy or checksum scan, so a hostile file cannot make
// the loader allocate or walk unbounded bytes.
constexpr std::size_t kMaxPackBytes = 128ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxPrefixNodesVisited = 20000;
// Top-K bound for every query. The candidate window shows 6 and the
// widest caller asks for 16, so 1024 is generous headroom; clamping
// here keeps pool arithmetic (maxResults * 8, maxResults + 2) from
// wrapping and keeps a keystroke query from materialising the whole
// lexicon because a caller passed an unbounded limit.
constexpr std::size_t kMaxTopK = 1024;
constexpr std::size_t kMaxDecodeExpansions = 200000;
constexpr std::size_t kMaxBeamWidth = 4096;

std::size_t ClampTopK(std::size_t maxResults) {
  return std::min(maxResults, kMaxTopK);
}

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
    if (i + length > text.size()) {
      return false;
    }
    for (std::size_t j = 1; j < length; ++j) {
      const auto next = static_cast<unsigned char>(text[i + j]);
      if ((next & 0xC0U) != 0x80U) {
        return false;
      }
      codePoint = (codePoint << 6U) | (next & 0x3FU);
    }
    const std::uint32_t minimum = [length] {
      if (length == 2) {
        return 0x80U;
      }
      if (length == 3) {
        return 0x800U;
      }
      return 0x10000U;
    }();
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
    parsed = (parsed * 10) + static_cast<std::uint64_t>(c - '0');
  }
  if (parsed == 0 || parsed > std::numeric_limits<std::uint32_t>::max()) {
    return false;
  }
  value = static_cast<std::uint32_t>(parsed);
  return true;
}

// Splits one TSV line into at most four fields (the widest grammar
// is the next-word trigram row). A fifth field fails immediately,
// without scanning or allocating for the rest of the line: a line
// of millions of tabs inside the byte cap must not amplify into a
// field vector proportional to its tab count.
bool SplitTabs(std::string_view line, std::array<std::string_view, 4> &fields,
               std::size_t &fieldCount) {
  fieldCount = 0;
  std::size_t start = 0;
  while (true) {
    if (fieldCount == fields.size()) {
      return false;
    }
    const std::size_t tab = line.find('\t', start);
    fields[fieldCount++] =
        line.substr(start, tab == std::string_view::npos ? tab : tab - start);
    if (tab == std::string_view::npos) {
      return true;
    }
    start = tab + 1;
  }
}

template <typename Fn> bool ForEachTsvLine(std::string_view tsv, Fn fn) {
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
  maxResults = ClampTopK(maxResults);
  if (maxResults == 0) {
    suggestions.clear();
    return;
  }
  std::ranges::sort(suggestions, [](const Suggestion &a, const Suggestion &b) {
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

// Bounded top-K accumulation: callers push every candidate they scan,
// and once the buffer reaches a small multiple of the limit it is
// compacted to the best maxResults so far. Compaction is exact --
// the final top-K is always a subset of (best K so far) plus later
// candidates -- so memory stays O(K) however wide the scan is,
// instead of collecting and sorting every match on a keystroke.
void OfferSuggestion(std::vector<Suggestion> &results, Suggestion suggestion,
                     std::size_t maxResults) {
  results.push_back(std::move(suggestion));
  if (results.size() >= ClampTopK(maxResults) * 8) {
    SortSuggestions(results, maxResults);
  }
}

std::unordered_map<std::string, double> CorrectionVariants(const std::string &input);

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
      (static_cast<std::uint64_t>(static_cast<std::uint32_t>(arc.from)) << 8U) | firstByte;
  arcsByFromInput_[key].push_back(arcs_.size());
  arcs_.push_back(std::move(arc));
  return true;
}

void WeightedTransducer::Finalize() {
  for (auto &[key, indices] : arcsByFromInput_) {
    (void)key;
    std::ranges::sort(indices, [this](std::size_t a, std::size_t b) {
      return arcs_[a].weight < arcs_[b].weight;
    });
  }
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
  // Clamp before any reserve/visit-cap arithmetic: an unbounded
  // limit would wrap maxExpansions + 1 / maxResults + 2 or ask the
  // arena for an allocation no keystroke can afford.
  maxResults = ClampTopK(maxResults);
  maxExpansions = std::min(maxExpansions, kMaxDecodeExpansions);
  if (maxResults == 0 || maxExpansions == 0) {
    return results;
  }

  // Paths form an arena of parent links; output text is materialised
  // only for emitted results, so expanding a path never copies strings.
  struct PathNode {
    std::int32_t parent = -1;
    std::string_view outputPiece;
  };
  struct Path {
    double cost;
    std::size_t position;
    int state;
    std::int32_t node;
    bool operator>(const Path &other) const {
      return std::tie(cost, position, state, node) >
             std::tie(other.cost, other.position, other.state, other.node);
    }
  };
  std::vector<PathNode> arena;
  arena.reserve(maxExpansions + 1);
  arena.push_back(PathNode{});

  std::priority_queue<Path, std::vector<Path>, std::greater<>> queue;
  queue.push(Path{.cost = 0.0, .position = 0, .state = startState_, .node = 0});
  // Bound re-visits of the same (position, state) so epsilon cycles and
  // highly ambiguous models terminate; keep enough visits for n-best.
  const std::size_t visitCap = maxResults + 2;
  std::unordered_map<std::uint64_t, std::size_t> visits;
  visits.reserve(maxExpansions * 2);
  std::unordered_set<std::string> emitted;
  std::size_t expansions = 0;

  const auto materialise = [&arena](std::int32_t node) {
    std::vector<std::string_view> pieces;
    for (std::int32_t current = node; current > 0;
         current = arena[static_cast<std::size_t>(current)].parent) {
      pieces.push_back(arena[static_cast<std::size_t>(current)].outputPiece);
    }
    std::string output;
    for (const std::string_view piece : std::views::reverse(pieces)) {
      output.append(piece);
    }
    return output;
  };

  while (!queue.empty() && expansions < maxExpansions && results.size() < maxResults) {
    const Path path = queue.top();
    queue.pop();
    ++expansions;

    const auto visitKey =
        (static_cast<std::uint64_t>(path.position) << 32U) ^ static_cast<std::uint32_t>(path.state);
    if (++visits[visitKey] > visitCap) {
      continue;
    }

    if (path.position == input.size()) {
      const auto finalIt = finalWeights_.find(path.state);
      if (finalIt != finalWeights_.end()) {
        std::string output = materialise(path.node);
        if (!output.empty() && emitted.insert(output).second) {
          results.push_back(
              Suggestion{.text = std::move(output), .score = -(path.cost + finalIt->second)});
          if (results.size() >= maxResults) {
            break;
          }
        }
      }
    }

    const auto tryArcs = [&](unsigned char firstByte) {
      const std::uint64_t key =
          (static_cast<std::uint64_t>(static_cast<std::uint32_t>(path.state)) << 8U) | firstByte;
      const auto arcsIt = arcsByFromInput_.find(key);
      if (arcsIt == arcsByFromInput_.end()) {
        return;
      }
      for (const std::size_t arcIndex : arcsIt->second) {
        const Arc &arc = arcs_[arcIndex];
        std::size_t nextPosition = path.position;
        if (!arc.inputText.empty()) {
          if (input.substr(path.position, arc.inputText.size()) != arc.inputText) {
            continue;
          }
          nextPosition += arc.inputText.size();
        } else if (arc.input != '\0') {
          if (path.position >= input.size() || input[path.position] != arc.input) {
            continue;
          }
          nextPosition += 1;
        }
        arena.push_back(PathNode{.parent = path.node, .outputPiece = arc.output});
        queue.push(Path{
            .cost = path.cost + arc.weight,
            .position = nextPosition,
            .state = arc.to,
            .node = static_cast<std::int32_t>(arena.size() - 1),
        });
      }
    };
    tryArcs(0);
    if (path.position < input.size()) {
      tryArcs(static_cast<unsigned char>(input[path.position]));
    }
  }
  return results;
}

std::vector<Suggestion> WeightedTransducer::DecodeBeam(std::string_view input,
                                                       std::size_t maxResults,
                                                       std::size_t beamWidth) const {
  std::vector<Suggestion> results;
  maxResults = ClampTopK(maxResults);
  beamWidth = std::min(beamWidth, kMaxBeamWidth);
  if (maxResults == 0 || beamWidth == 0) {
    return results;
  }
  struct PathNode {
    std::int32_t parent = -1;
    std::string_view outputPiece;
  };
  struct Hypothesis {
    double cost;
    int state;
    std::int32_t node;
  };
  std::vector<PathNode> arena;
  arena.push_back(PathNode{});
  // Hypotheses bucketed by input position; arcs consume 0-3 bytes, so
  // a position is final once every shorter position has been processed.
  std::vector<std::vector<Hypothesis>> buckets(input.size() + 1);
  buckets[0].push_back(Hypothesis{.cost = 0.0, .state = startState_, .node = 0});

  const auto arcsFor = [this](int state, unsigned char firstByte) {
    const std::uint64_t key =
        (static_cast<std::uint64_t>(static_cast<std::uint32_t>(state)) << 8U) | firstByte;
    const auto it = arcsByFromInput_.find(key);
    return it == arcsByFromInput_.end() ? nullptr : &it->second;
  };

  const auto pruneBucket = [&maxResults, beamWidth](std::vector<Hypothesis> &bucket) {
    std::ranges::sort(bucket,
                      [](const Hypothesis &a, const Hypothesis &b) { return a.cost < b.cost; });
    std::unordered_map<int, std::size_t> perState;
    std::vector<Hypothesis> kept;
    kept.reserve(std::min(bucket.size(), beamWidth));
    for (const Hypothesis &hypothesis : bucket) {
      if (kept.size() >= beamWidth) {
        break;
      }
      if (++perState[hypothesis.state] > maxResults + 2) {
        continue;
      }
      kept.push_back(hypothesis);
    }
    bucket = std::move(kept);
  };

  for (std::size_t position = 0; position <= input.size(); ++position) {
    std::vector<Hypothesis> &bucket = buckets[position];
    pruneBucket(bucket);
    // Epsilon closure from the pruned beam only: backoff arcs must not
    // multiply an unpruned bucket.
    for (int round = 0; round < 3; ++round) {
      const std::size_t snapshot = bucket.size();
      bool added = false;
      for (std::size_t i = 0; i < snapshot; ++i) {
        const Hypothesis hypothesis = bucket[i];
        const std::vector<std::size_t> *arcs = arcsFor(hypothesis.state, 0);
        if (arcs == nullptr) {
          continue;
        }
        for (const std::size_t arcIndex : *arcs) {
          const Arc &arc = arcs_[arcIndex];
          arena.push_back(PathNode{.parent = hypothesis.node, .outputPiece = arc.output});
          bucket.push_back(Hypothesis{
              .cost = hypothesis.cost + arc.weight,
              .state = arc.to,
              .node = static_cast<std::int32_t>(arena.size() - 1),
          });
          added = true;
        }
      }
      if (!added) {
        break;
      }
      pruneBucket(bucket);
    }

    if (position == input.size()) {
      break;
    }
    for (const Hypothesis &hypothesis : bucket) {
      const std::vector<std::size_t> *arcs =
          arcsFor(hypothesis.state, static_cast<unsigned char>(input[position]));
      if (arcs == nullptr) {
        continue;
      }
      std::size_t expanded = 0;
      for (const std::size_t arcIndex : *arcs) {
        if (expanded >= 16) {
          break; // arcs are weight-sorted after Finalize()
        }
        const Arc &arc = arcs_[arcIndex];
        std::size_t consumed = 0;
        if (!arc.inputText.empty()) {
          if (input.substr(position, arc.inputText.size()) != arc.inputText) {
            continue;
          }
          consumed = arc.inputText.size();
        } else if (arc.input != '\0') {
          if (input[position] != arc.input) {
            continue;
          }
          consumed = 1;
        } else {
          continue; // epsilon handled in the closure above
        }
        ++expanded;
        arena.push_back(PathNode{.parent = hypothesis.node, .outputPiece = arc.output});
        buckets[position + consumed].push_back(Hypothesis{
            .cost = hypothesis.cost + arc.weight,
            .state = arc.to,
            .node = static_cast<std::int32_t>(arena.size() - 1),
        });
      }
    }
  }

  std::unordered_set<std::string> emitted;
  for (const Hypothesis &hypothesis : buckets[input.size()]) {
    const auto finalIt = finalWeights_.find(hypothesis.state);
    if (finalIt == finalWeights_.end()) {
      continue;
    }
    std::vector<std::string_view> pieces;
    for (std::int32_t current = hypothesis.node; current > 0;
         current = arena[static_cast<std::size_t>(current)].parent) {
      pieces.push_back(arena[static_cast<std::size_t>(current)].outputPiece);
    }
    std::string output;
    for (const std::string_view piece : std::views::reverse(pieces)) {
      output.append(piece);
    }
    if (!output.empty() && emitted.insert(output).second) {
      results.push_back(
          Suggestion{.text = std::move(output), .score = -(hypothesis.cost + finalIt->second)});
    }
  }
  SortSuggestions(results, maxResults);
  return results;
}

bool SuggestionEngine::LoadLexiconTsv(std::string_view tsv) {
  std::vector<LexiconEntry> parsed;
  const bool ok = ForEachTsvLine(tsv, [&](std::string_view line) {
    std::array<std::string_view, 4> fields{};
    std::size_t fieldCount = 0;
    if (!SplitTabs(line, fields, fieldCount) || fieldCount < 2 || fieldCount > 3 ||
        parsed.size() >= kMaxLexiconEntries) {
      return false;
    }
    LexiconEntry entry;
    if (!NormalizeRomanKey(fields[0], entry.roman) || !IsValidWordUtf8(fields[1])) {
      return false;
    }
    entry.bangla = unicode::NormalizeNuktaFormsUtf8(fields[1]);
    if (fieldCount == 3 && !ParseCount(fields[2], entry.frequency)) {
      return false;
    }
    parsed.push_back(std::move(entry));
    return true;
  });
  if (!ok) {
    return false;
  }

  const std::unique_lock lock(gate_);
  mapped_.reset();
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
    std::array<std::string_view, 4> fields{};
    std::size_t fieldCount = 0;
    if (!SplitTabs(line, fields, fieldCount) || (fieldCount != 3 && fieldCount != 4) ||
        ++rows > kMaxNextWordRows) {
      return false;
    }
    std::uint32_t count = 0;
    if (!ParseCount(fields[fieldCount - 1], count)) {
      return false;
    }
    for (std::size_t i = 0; i + 2 < fieldCount; ++i) {
      if (!IsValidWordUtf8(fields[i])) {
        return false;
      }
    }
    const std::string next = unicode::NormalizeNuktaFormsUtf8(fields[fieldCount - 2]);
    if (!IsValidWordUtf8(next)) {
      return false;
    }
    if (fieldCount == 3) {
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

  const std::unique_lock lock(gate_);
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
  const std::unique_lock lock(gate_);
  if (entries_.size() >= kMaxLexiconEntries &&
      !entryIndex_.contains(entry.roman + '\x1f' + entry.bangla)) {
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
  maxResults = ClampTopK(maxResults);
  std::string prefix;
  if (maxResults == 0 || !NormalizeRomanKey(romanPrefix, prefix)) {
    return results;
  }

  {
    std::shared_ptr<const MappedLexicon> mapped;
    {
      const std::shared_lock lock(gate_);
      mapped = mapped_;
    }
    if (mapped) {
      return MappedComplete(*mapped, prefix, maxResults);
    }
  }
  const std::shared_lock lock(gate_);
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
  frontier.push(FrontierNode{
      .bestPossible = 1000.0 + start->subtreeBestScore,
      .node = start,
      .exactLevel = true,
  });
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
        pool.push(Suggestion{.text = entries_[entryIndex].bangla, .score = score});
      } else if (score > pool.top().score) {
        pool.pop();
        pool.push(Suggestion{.text = entries_[entryIndex].bangla, .score = score});
      }
    }
    for (const auto &[childChar, childNode] : current.node->children) {
      (void)childChar;
      const TrieNode *child = &trie_[static_cast<std::size_t>(childNode)];
      frontier.push(FrontierNode{
          .bestPossible = child->subtreeBestScore,
          .node = child,
          .exactLevel = false,
      });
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
  maxResults = ClampTopK(maxResults);
  std::string input;
  if (maxResults == 0 || !NormalizeRomanKey(romanInput, input)) {
    return results;
  }

  {
    std::shared_ptr<const MappedLexicon> mapped;
    {
      const std::shared_lock lock(gate_);
      mapped = mapped_;
    }
    if (mapped) {
      return MappedCorrect(*mapped, input, maxResults);
    }
  }
  const std::shared_lock lock(gate_);
  for (const auto &[key, cost] : CorrectionVariants(input)) {
    const TrieNode *node = FindNodeLocked(key);
    if (node == nullptr) {
      continue;
    }
    for (const std::size_t entryIndex : node->entries) {
      const LexiconEntry &entry = entries_[entryIndex];
      const double exactBonus = cost == 0.0 ? 1000.0 : 0.0;
      OfferSuggestion(
          results,
          Suggestion{.text = entry.bangla, .score = exactBonus + entryScores_[entryIndex] - cost},
          maxResults);
    }
  }
  SortSuggestions(results, maxResults);
  return results;
}

std::vector<Suggestion> SuggestionEngine::PredictNext(std::string_view previousWord,
                                                      std::size_t maxResults) const {
  std::vector<Suggestion> results;
  maxResults = ClampTopK(maxResults);
  if (maxResults == 0 || !IsValidWordUtf8(previousWord)) {
    return results;
  }
  const std::string context = unicode::NormalizeNuktaFormsUtf8(previousWord);
  const std::shared_lock lock(gate_);
  const auto it = bigrams_.rows.find(context);
  if (it == bigrams_.rows.end()) {
    return results;
  }
  const auto total = static_cast<double>(bigrams_.totals.at(context));
  for (const auto &[word, count] : it->second) {
    OfferSuggestion(
        results, Suggestion{.text = word, .score = std::log(static_cast<double>(count) / total)},
        maxResults);
  }
  SortSuggestions(results, maxResults);
  return results;
}

std::vector<Suggestion> SuggestionEngine::PredictNext(std::string_view previousWord2,
                                                      std::string_view previousWord,
                                                      std::size_t maxResults) const {
  std::vector<Suggestion> results;
  maxResults = ClampTopK(maxResults);
  if (maxResults == 0 || !IsValidWordUtf8(previousWord2) || !IsValidWordUtf8(previousWord)) {
    return results;
  }
  const std::string context = unicode::NormalizeNuktaFormsUtf8(previousWord2) + '\x1f' +
                              unicode::NormalizeNuktaFormsUtf8(previousWord);
  {
    const std::shared_lock lock(gate_);
    const auto it = trigrams_.rows.find(context);
    if (it != trigrams_.rows.end()) {
      const auto total = static_cast<double>(trigrams_.totals.at(context));
      for (const auto &[word, count] : it->second) {
        // Trigram evidence outranks any bigram backoff candidate.
        OfferSuggestion(results,
                        Suggestion{
                            .text = word,
                            .score = 1000.0 + std::log(static_cast<double>(count) / total),
                        },
                        maxResults);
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
  const std::shared_lock lock(gate_);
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
      transducer.AddArc(WeightedTransducer::Arc{
          .from = static_cast<int>(nodeIndex),
          .to = childNode,
          .input = childChar,
          .output = {},
          .weight = 0.0,
          .inputText = {},
      });
    }
    for (const std::size_t entryIndex : trie_[nodeIndex].entries) {
      const LexiconEntry &entry = entries_[entryIndex];
      const int finalState = nextState++;
      transducer.AddArc(WeightedTransducer::Arc{
          .from = static_cast<int>(nodeIndex),
          .to = finalState,
          .input = '\0',
          .output = entry.bangla,
          .weight = 0.0,
          .inputText = {},
      });
      transducer.SetFinal(finalState, maxScore - FrequencyScore(entry.frequency));
    }
  }
  return transducer;
}

std::size_t SuggestionEngine::LexiconSize() const {
  const std::shared_lock lock(gate_);
  return mapped_ ? mapped_->entryCount : entries_.size();
}

std::size_t SuggestionEngine::BigramContextCount() const {
  const std::shared_lock lock(gate_);
  return bigrams_.rows.size();
}

std::size_t SuggestionEngine::TrigramContextCount() const {
  const std::shared_lock lock(gate_);
  return trigrams_.rows.size();
}

namespace {

// SUBDAT1 layout (little-endian, all offsets from pack start):
//   header 64 bytes: magic, version, counts, section offsets, maxScore
//   nodes:      nodeCount * {i32 base, i32 check}   (double-array trie)
//   terminals:  terminalCount * {u32 node, u32 entryStart} sorted by node
//   entries:    entryCount * u32 (poolIndex | quantizedWeight << 24)
//   poolBlocks: blockCount * u32 offsets into the pool (front-coding
//               restarts every 16 strings)
//   pool:       front-coded Bangla strings sorted lexicographically
//   trailer:    u64 FNV-1a checksum over everything before it
constexpr std::string_view kLexiconPackMagic = "SUBDAT1\n";
constexpr std::size_t kPackHeaderBytes = 64;
constexpr std::size_t kPoolBlockSize = 16;

std::uint64_t PackChecksum(const std::byte *data, std::size_t size) {
  std::uint64_t hash = 1469598103934665603ULL;
  for (std::size_t i = 0; i < size; ++i) {
    hash ^= static_cast<unsigned char>(data[i]);
    hash *= 1099511628211ULL;
  }
  return hash;
}

void AppendU32(std::string &out, std::uint32_t value) {
  for (unsigned int i = 0; i < 4U; ++i) {
    out.push_back(static_cast<char>((value >> (8U * i)) & 0xffU));
  }
}

void AppendI32(std::string &out, std::int32_t value) {
  AppendU32(out, static_cast<std::uint32_t>(value));
}

std::uint32_t ReadU32(const std::byte *data, std::size_t offset) {
  std::uint32_t value = 0;
  for (unsigned int i = 0; i < 4U; ++i) {
    value |= static_cast<std::uint32_t>(static_cast<unsigned char>(data[offset + i])) << (8U * i);
  }
  return value;
}

std::int32_t ReadI32(const std::byte *data, std::size_t offset) {
  return static_cast<std::int32_t>(ReadU32(data, offset));
}

void AppendVarint(std::string &out, std::uint64_t value) {
  while (value >= 0x80) {
    out.push_back(static_cast<char>((value & 0x7fU) | 0x80U));
    value >>= 7U;
  }
  out.push_back(static_cast<char>(value));
}

bool ReadVarint(const std::byte *data, std::size_t size, std::size_t &offset,
                std::uint64_t &value) {
  value = 0;
  unsigned int shift = 0;
  while (offset < size) {
    const auto byte = static_cast<unsigned char>(data[offset++]);
    const std::uint64_t bits = byte & 0x7fU;
    // A crafted varint must not shift past the value width (undefined)
    // or silently drop high bits into a small, plausible length.
    if (shift >= 64U || bits > (std::numeric_limits<std::uint64_t>::max() >> shift)) {
      return false;
    }
    value |= bits << shift;
    if ((byte & 0x80U) == 0U) {
      return true;
    }
    shift += 7U;
  }
  return false;
}

// Proves every structure the mapped readers trust, so a pack with a
// valid checksum but crafted contents is rejected at load instead of
// reading out of bounds on the keystroke path: terminal ranges must
// partition the entries, entry pool indices must exist, the
// double-array parent links must be consistent, acyclic and no deeper
// than a Roman key (64), and the front-coded pool must decode exactly
// to the end of the body with block offsets at the block starts.
bool ValidLexiconPackBody(const std::byte *data, std::size_t bodySize, std::uint32_t entryCount,
                          std::uint32_t nodeCount, std::uint32_t poolCount,
                          std::uint32_t terminalCount, std::size_t nodesOffset,
                          std::size_t terminalsOffset, std::size_t entriesOffset,
                          std::size_t poolBlocksOffset, std::size_t poolOffset) {
  if (nodeCount == 0 || terminalCount > entryCount || (entryCount == 0) != (terminalCount == 0) ||
      (entryCount == 0) != (poolCount == 0)) {
    return false;
  }
  const auto baseAt = [&](std::uint32_t node) {
    return ReadI32(data, nodesOffset + (static_cast<std::size_t>(node) * 8));
  };
  const auto checkAt = [&](std::uint32_t node) {
    return ReadI32(data, nodesOffset + (static_cast<std::size_t>(node) * 8) + 4);
  };
  if (checkAt(0) != -2 || baseAt(0) < 0) {
    return false;
  }
  std::vector<std::int32_t> depth(nodeCount, -1);
  depth[0] = 0;
  for (std::uint32_t node = 1; node < nodeCount; ++node) {
    const std::int32_t parent = checkAt(node);
    if (parent == -1) {
      if (baseAt(node) != 0) {
        return false; // unoccupied slots carry no transitions
      }
      continue;
    }
    if (parent < 0 || std::cmp_greater_equal(parent, nodeCount) || baseAt(node) < 0 ||
        (parent != 0 && checkAt(static_cast<std::uint32_t>(parent)) == -1)) {
      return false;
    }
    const std::int32_t parentBase = baseAt(static_cast<std::uint32_t>(parent));
    const std::int64_t code = static_cast<std::int64_t>(node) - parentBase;
    if (parentBase <= 0 || code < 1 || code > 28) {
      return false; // the parent must actually transition to this node
    }
  }
  for (std::uint32_t node = 1; node < nodeCount; ++node) {
    if (checkAt(node) == -1 || depth[node] >= 0) {
      continue;
    }
    // Walk to the root (or a node of known depth). A parent cycle or a
    // chain deeper than any Roman key never arrives within 64 steps.
    std::vector<std::uint32_t> path;
    std::uint32_t at = node;
    while (depth[at] < 0) {
      path.push_back(at);
      if (path.size() > 64) {
        return false;
      }
      at = static_cast<std::uint32_t>(checkAt(at));
    }
    std::int32_t atDepth = depth[at];
    for (const std::uint32_t pathNode : std::ranges::reverse_view(path)) {
      depth[pathNode] = ++atDepth;
      if (atDepth > 64) {
        return false;
      }
    }
  }
  std::uint32_t previousNode = 0;
  std::uint32_t previousStart = 0;
  for (std::uint32_t i = 0; i < terminalCount; ++i) {
    const std::uint32_t node = ReadU32(data, terminalsOffset + (static_cast<std::size_t>(i) * 8));
    const std::uint32_t start =
        ReadU32(data, terminalsOffset + (static_cast<std::size_t>(i) * 8) + 4);
    // Sorted by node, every terminal owns at least one entry, and the
    // ranges together cover [0, entryCount) exactly.
    if (node == 0 || node >= nodeCount || checkAt(node) == -1 ||
        (i > 0 && (node <= previousNode || start <= previousStart)) || (i == 0 && start != 0) ||
        start >= entryCount) {
      return false;
    }
    previousNode = node;
    previousStart = start;
  }
  for (std::uint32_t i = 0; i < entryCount; ++i) {
    const std::uint32_t packed = ReadU32(data, entriesOffset + (static_cast<std::size_t>(i) * 4U));
    if ((packed & 0xffffffU) >= poolCount) {
      return false;
    }
  }
  std::size_t offset = poolOffset;
  std::uint64_t previousSize = 0;
  for (std::uint32_t i = 0; i < poolCount; ++i) {
    if (i % kPoolBlockSize == 0) {
      if (ReadU32(data, poolBlocksOffset + ((i / kPoolBlockSize) * 4ULL)) != offset - poolOffset) {
        return false;
      }
      previousSize = 0;
    }
    std::uint64_t shared = 0;
    std::uint64_t suffix = 0;
    if (!ReadVarint(data, bodySize, offset, shared) ||
        !ReadVarint(data, bodySize, offset, suffix) || shared > previousSize ||
        (i % kPoolBlockSize == 0 && shared != 0) || suffix > bodySize - offset) {
      return false;
    }
    offset += static_cast<std::size_t>(suffix);
    previousSize = shared + suffix;
  }
  return offset == bodySize;
}

// Roman key alphabet codes 1..28 (0 is never a transition).
int RomanCode(char c) {
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 1;
  }
  if (c == '\'') {
    return 27;
  }
  if (c == '-') {
    return 28;
  }
  return 0;
}

char CodeRoman(int code) {
  if (code >= 1 && code <= 26) {
    return static_cast<char>('a' + code - 1);
  }
  return code == 27 ? '\'' : '-';
}

std::unordered_map<std::string, double> CorrectionVariants(const std::string &input) {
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
  static constexpr auto kEquivalences =
      std::to_array<std::pair<std::string_view, std::string_view>>({
          {"ph", "f"}, {"f", "ph"}, {"sh", "s"}, {"s", "sh"}, {"ch", "c"}, {"c", "ch"}, {"kh", "k"},
          {"gh", "g"}, {"jh", "j"}, {"th", "t"}, {"dh", "d"}, {"bh", "v"}, {"v", "b"},  {"z", "j"},
          {"oo", "u"}, {"u", "oo"}, {"ee", "i"}, {"i", "ee"}, {"aa", "a"}, {"a", "aa"},
      });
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
  return variants;
}

} // namespace

std::vector<LexiconEntry> SuggestionEngine::Entries() const {
  std::shared_ptr<const MappedLexicon> mapped;
  {
    const std::shared_lock lock(gate_);
    mapped = mapped_;
    if (!mapped) {
      return entries_;
    }
  }
  // Materialise from the mapping by walking the double-array trie.
  std::vector<LexiconEntry> entries;
  entries.reserve(mapped->entryCount);
  struct Frame {
    std::uint32_t node = 0;
    std::string roman;
  };
  std::vector<Frame> stack{{.node = 0, .roman = {}}};
  while (!stack.empty()) {
    Frame frame = std::move(stack.back());
    stack.pop_back();
    const std::size_t terminal = [&] {
      std::size_t lo = 0;
      std::size_t hi = mapped->terminalCount;
      while (lo < hi) {
        const std::size_t mid = (lo + hi) / 2;
        if (ReadU32(mapped->data, mapped->terminalsOffset + (mid * 8)) < frame.node) {
          lo = mid + 1;
        } else {
          hi = mid;
        }
      }
      return lo;
    }();
    if (terminal < mapped->terminalCount &&
        ReadU32(mapped->data, mapped->terminalsOffset + (terminal * 8)) == frame.node) {
      const std::uint32_t start =
          ReadU32(mapped->data, mapped->terminalsOffset + (terminal * 8) + 4);
      const std::uint32_t end =
          terminal + 1 < mapped->terminalCount
              ? ReadU32(mapped->data, mapped->terminalsOffset + ((terminal + 1) * 8) + 4)
              : mapped->entryCount;
      for (std::uint32_t i = start; i < end; ++i) {
        const std::uint32_t packed =
            ReadU32(mapped->data, mapped->entriesOffset + (static_cast<std::size_t>(i) * 4U));
        const double score = static_cast<double>(packed >> 24U) / 255.0 * mapped->maxScore;
        // Saturate instead of casting an out-of-range double (undefined
        // behaviour) if a future pack ever carries a larger maxScore.
        const double frequency =
            std::min(std::expm1(score) + 1.0,
                     static_cast<double>(std::numeric_limits<std::uint32_t>::max()));
        entries.push_back(LexiconEntry{
            .roman = frame.roman,
            .bangla = MappedPoolString(*mapped, packed & 0xffffffU),
            .frequency = static_cast<std::uint32_t>(frequency),
        });
      }
    }
    const std::int32_t base =
        ReadI32(mapped->data, mapped->nodesOffset + (static_cast<std::size_t>(frame.node) * 8));
    if (base <= 0) {
      continue;
    }
    for (int code = 28; code >= 1; --code) {
      const std::int64_t child = static_cast<std::int64_t>(base) + code;
      if (child < 0 || std::cmp_greater_equal(child, mapped->nodeCount)) {
        continue;
      }
      if (ReadI32(mapped->data, mapped->nodesOffset + (static_cast<std::size_t>(child) * 8) + 4) ==
          static_cast<std::int32_t>(frame.node)) {
        stack.push_back(Frame{
            .node = static_cast<std::uint32_t>(child),
            .roman = frame.roman + CodeRoman(code),
        });
      }
    }
  }
  return entries;
}

std::string SuggestionEngine::SerializeLexiconPack() const {
  {
    const std::shared_lock lock(gate_);
    if (mapped_) {
      return {reinterpret_cast<const char *>(mapped_->data), mapped_->size};
    }
  }
  std::vector<LexiconEntry> sorted = Entries();
  std::ranges::sort(sorted, [](const LexiconEntry &a, const LexiconEntry &b) {
    return a.roman != b.roman ? a.roman < b.roman : a.bangla < b.bangla;
  });

  // Front-coded Bangla pool.
  std::vector<std::string> pool;
  pool.reserve(sorted.size());
  for (const LexiconEntry &entry : sorted) {
    pool.push_back(entry.bangla);
  }
  std::ranges::sort(pool);
  const auto duplicates = std::ranges::unique(pool);
  pool.erase(duplicates.begin(), duplicates.end());
  std::unordered_map<std::string, std::uint32_t> poolIndex;
  for (std::size_t i = 0; i < pool.size(); ++i) {
    poolIndex.emplace(pool[i], static_cast<std::uint32_t>(i));
  }
  std::string poolBytes;
  std::vector<std::uint32_t> poolBlocks;
  for (std::size_t i = 0; i < pool.size(); ++i) {
    if (i % kPoolBlockSize == 0) {
      poolBlocks.push_back(static_cast<std::uint32_t>(poolBytes.size()));
    }
    std::size_t shared = 0;
    if (i % kPoolBlockSize != 0) {
      const std::string &previous = pool[i - 1];
      while (shared < previous.size() && shared < pool[i].size() &&
             previous[shared] == pool[i][shared]) {
        ++shared;
      }
    }
    AppendVarint(poolBytes, shared);
    AppendVarint(poolBytes, pool[i].size() - shared);
    poolBytes.append(pool[i].substr(shared));
  }

  // Trie over Roman keys, then double-array assignment (breadth-first,
  // first-fit base search with a moving hint).
  struct BuildNode {
    std::vector<std::pair<int, int>> children; // code, node index
    std::vector<std::size_t> entryIndices;
  };
  std::vector<BuildNode> trie(1);
  for (std::size_t i = 0; i < sorted.size(); ++i) {
    int node = 0;
    for (const char c : sorted[i].roman) {
      const int code = RomanCode(c);
      int next = -1;
      for (const auto &[childCode, childNode] : trie[static_cast<std::size_t>(node)].children) {
        if (childCode == code) {
          next = childNode;
          break;
        }
      }
      if (next < 0) {
        next = static_cast<int>(trie.size());
        trie[static_cast<std::size_t>(node)].children.emplace_back(code, next);
        trie.emplace_back();
      }
      node = next;
    }
    trie[static_cast<std::size_t>(node)].entryIndices.push_back(i);
  }

  std::vector<std::int32_t> base(trie.size() + 64, 0);
  std::vector<std::int32_t> check(trie.size() + 64, -1);
  std::vector<int> daIndex(trie.size(), -1);
  daIndex[0] = 0;
  check[0] = -2;
  std::vector<int> queue{0};
  std::size_t hint = 1;
  for (std::size_t head = 0; head < queue.size(); ++head) {
    const int node = queue[head];
    const auto &children = trie[static_cast<std::size_t>(node)].children;
    if (children.empty()) {
      continue;
    }
    std::size_t candidate = hint;
    while (true) {
      bool fits = true;
      for (const auto &[code, child] : children) {
        (void)child;
        const std::size_t slot = candidate + static_cast<std::size_t>(code);
        if (slot >= check.size()) {
          base.resize(slot + 64, 0);
          check.resize(slot + 64, -1);
        }
        if (check[slot] != -1) {
          fits = false;
          break;
        }
      }
      if (fits) {
        break;
      }
      ++candidate;
    }
    hint = candidate;
    base[static_cast<std::size_t>(daIndex[static_cast<std::size_t>(node)])] =
        static_cast<std::int32_t>(candidate);
    for (const auto &[code, child] : children) {
      const std::size_t slot = candidate + static_cast<std::size_t>(code);
      check[slot] = daIndex[static_cast<std::size_t>(node)];
      daIndex[static_cast<std::size_t>(child)] = static_cast<int>(slot);
      queue.push_back(child);
    }
  }
  std::size_t nodeCount = check.size();
  while (nodeCount > 0 && check[nodeCount - 1] == -1) {
    --nodeCount;
  }

  std::uint32_t maxFrequency = 1;
  for (const LexiconEntry &entry : sorted) {
    maxFrequency = std::max(maxFrequency, entry.frequency);
  }
  const double maxScore = FrequencyScore(maxFrequency);

  // Entries grouped by terminal node in double-array node order.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> terminals;
  std::vector<std::uint32_t> packedEntries;
  std::vector<int> nodeOrder(trie.size());
  for (std::size_t i = 0; i < trie.size(); ++i) {
    nodeOrder[i] = static_cast<int>(i);
  }
  std::ranges::sort(nodeOrder, [&daIndex](int a, int b) {
    return daIndex[static_cast<std::size_t>(a)] < daIndex[static_cast<std::size_t>(b)];
  });
  for (const int node : nodeOrder) {
    const auto &indices = trie[static_cast<std::size_t>(node)].entryIndices;
    if (indices.empty()) {
      continue;
    }
    terminals.emplace_back(static_cast<std::uint32_t>(daIndex[static_cast<std::size_t>(node)]),
                           static_cast<std::uint32_t>(packedEntries.size()));
    for (const std::size_t index : indices) {
      const LexiconEntry &entry = sorted[index];
      const auto quantized = static_cast<std::uint32_t>(
          std::lround(255.0 * FrequencyScore(entry.frequency) / maxScore));
      packedEntries.push_back(poolIndex.at(entry.bangla) | (quantized << 24U));
    }
  }

  const std::size_t nodesOffset = kPackHeaderBytes;
  const std::size_t terminalsOffset = nodesOffset + (nodeCount * 8);
  const std::size_t entriesOffset = terminalsOffset + (terminals.size() * 8);
  const std::size_t poolBlocksOffset = entriesOffset + (packedEntries.size() * 4);
  const std::size_t poolOffset = poolBlocksOffset + (poolBlocks.size() * 4);

  std::string out(kLexiconPackMagic);
  AppendU32(out, 1); // version
  AppendU32(out, static_cast<std::uint32_t>(sorted.size()));
  AppendU32(out, static_cast<std::uint32_t>(nodeCount));
  AppendU32(out, static_cast<std::uint32_t>(pool.size()));
  AppendU32(out, static_cast<std::uint32_t>(terminals.size()));
  AppendU32(out, static_cast<std::uint32_t>(nodesOffset));
  AppendU32(out, static_cast<std::uint32_t>(terminalsOffset));
  AppendU32(out, static_cast<std::uint32_t>(entriesOffset));
  AppendU32(out, static_cast<std::uint32_t>(poolBlocksOffset));
  AppendU32(out, static_cast<std::uint32_t>(poolOffset));
  const auto maxScoreFloat = static_cast<float>(maxScore);
  std::uint32_t maxScoreBits = 0;
  std::memcpy(&maxScoreBits, &maxScoreFloat, 4);
  AppendU32(out, maxScoreBits);
  out.resize(kPackHeaderBytes, '\0');
  for (std::size_t i = 0; i < nodeCount; ++i) {
    AppendI32(out, base[i]);
    AppendI32(out, check[i]);
  }
  for (const auto &[node, start] : terminals) {
    AppendU32(out, node);
    AppendU32(out, start);
  }
  for (const std::uint32_t packed : packedEntries) {
    AppendU32(out, packed);
  }
  for (const std::uint32_t block : poolBlocks) {
    AppendU32(out, block);
  }
  out.append(poolBytes);
  const std::uint64_t checksum =
      PackChecksum(reinterpret_cast<const std::byte *>(out.data()), out.size());
  for (unsigned int i = 0; i < 8U; ++i) {
    out.push_back(static_cast<char>((checksum >> (8U * i)) & 0xffU));
  }
  return out;
}

bool SuggestionEngine::LoadLexiconPack(std::string_view pack) {
  if (pack.size() > kMaxPackBytes) {
    return false; // refuse before copying the bytes into owned storage
  }
  const auto owned = std::make_shared<std::string>(pack);
  const std::span<const std::byte> bytes(reinterpret_cast<const std::byte *>(owned->data()),
                                         owned->size());
  return LoadLexiconPack(bytes, owned);
}

bool SuggestionEngine::LoadLexiconPack(std::span<const std::byte> pack,
                                       std::shared_ptr<const void> owner) {
  if (pack.size() < kPackHeaderBytes + 8 || pack.size() > kMaxPackBytes ||
      std::string_view(reinterpret_cast<const char *>(pack.data()), kLexiconPackMagic.size()) !=
          kLexiconPackMagic) {
    return false;
  }
  const std::byte *data = pack.data();
  auto mapped = std::make_shared<MappedLexicon>();
  mapped->owner = std::move(owner);
  mapped->data = data;
  mapped->size = pack.size();
  const std::uint32_t version = ReadU32(data, 8);
  mapped->entryCount = ReadU32(data, 12);
  mapped->nodeCount = ReadU32(data, 16);
  mapped->poolCount = ReadU32(data, 20);
  mapped->terminalCount = ReadU32(data, 24);
  mapped->nodesOffset = ReadU32(data, 28);
  mapped->terminalsOffset = ReadU32(data, 32);
  mapped->entriesOffset = ReadU32(data, 36);
  mapped->poolBlocksOffset = ReadU32(data, 40);
  mapped->poolOffset = ReadU32(data, 44);
  const std::uint32_t maxScoreBits = ReadU32(data, 48);
  std::memcpy(&mapped->maxScore, &maxScoreBits, 4);
  const std::size_t bodySize = pack.size() - 8;
  const std::size_t blockCount = (mapped->poolCount + kPoolBlockSize - 1) / kPoolBlockSize;
  // Header caps and section arithmetic first: a crafted header is
  // refused without checksumming or validating a body it cannot
  // legitimately describe.
  if (version != 1 || mapped->entryCount > kMaxLexiconEntries ||
      mapped->nodesOffset != kPackHeaderBytes ||
      mapped->terminalsOffset != mapped->nodesOffset + (mapped->nodeCount * 8ULL) ||
      mapped->entriesOffset != mapped->terminalsOffset + (mapped->terminalCount * 8ULL) ||
      mapped->poolBlocksOffset != mapped->entriesOffset + (mapped->entryCount * 4ULL) ||
      mapped->poolOffset != mapped->poolBlocksOffset + (blockCount * 4ULL) ||
      mapped->poolOffset > bodySize || !std::isfinite(mapped->maxScore) ||
      mapped->maxScore <= 0.0F ||
      // The builder's maxScore is log1p of a uint32 frequency; anything
      // larger makes Entries() cast an out-of-range expm1 (undefined).
      mapped->maxScore >
          static_cast<float>(FrequencyScore(std::numeric_limits<std::uint32_t>::max()))) {
    return false;
  }
  std::uint64_t stored = 0;
  for (unsigned int i = 0; i < 8U; ++i) {
    stored |= static_cast<std::uint64_t>(
                  static_cast<unsigned char>(data[pack.size() - 8 + static_cast<std::size_t>(i)]))
              << (8U * i);
  }
  if (stored != PackChecksum(data, pack.size() - 8) ||
      !ValidLexiconPackBody(data, bodySize, mapped->entryCount, mapped->nodeCount,
                            mapped->poolCount, mapped->terminalCount, mapped->nodesOffset,
                            mapped->terminalsOffset, mapped->entriesOffset,
                            mapped->poolBlocksOffset, mapped->poolOffset)) {
    return false;
  }
  const std::unique_lock lock(gate_);
  mapped_ = std::move(mapped);
  entries_.clear();
  entryScores_.clear();
  trie_.assign(1, TrieNode{});
  entryIndex_.clear();
  return true;
}

bool SuggestionEngine::HasMappedLexicon() const {
  const std::shared_lock lock(gate_);
  return mapped_ != nullptr;
}

std::string SuggestionEngine::MappedPoolString(const MappedLexicon &mapped,
                                               std::uint32_t poolIndex) {
  if (poolIndex >= mapped.poolCount) {
    return {};
  }
  const std::size_t block = poolIndex / kPoolBlockSize;
  std::size_t offset =
      mapped.poolOffset + ReadU32(mapped.data, mapped.poolBlocksOffset + (block * 4));
  const std::size_t bodySize = mapped.size - 8;
  std::string current;
  for (std::size_t i = block * kPoolBlockSize; i <= poolIndex; ++i) {
    std::uint64_t shared = 0;
    std::uint64_t suffix = 0;
    if (offset > bodySize || !ReadVarint(mapped.data, bodySize, offset, shared) ||
        !ReadVarint(mapped.data, bodySize, offset, suffix) || shared > current.size() ||
        suffix > bodySize - offset) {
      return {};
    }
    current.resize(static_cast<std::size_t>(shared));
    current.append(reinterpret_cast<const char *>(mapped.data) + offset,
                   static_cast<std::size_t>(suffix));
    offset += static_cast<std::size_t>(suffix);
  }
  return current;
}

// Double-array walk; returns the node index or -1.
std::int64_t SuggestionEngine::MappedWalk(const MappedLexicon &mapped, std::string_view roman) {
  std::int64_t node = 0;
  for (const char c : roman) {
    const int code = RomanCode(c);
    if (code == 0) {
      return -1;
    }
    const std::int32_t base =
        ReadI32(mapped.data, mapped.nodesOffset + (static_cast<std::size_t>(node) * 8));
    if (base <= 0) {
      return -1;
    }
    const std::int64_t child = static_cast<std::int64_t>(base) + code;
    if (child < 0 || std::cmp_greater_equal(child, mapped.nodeCount) ||
        ReadI32(mapped.data, mapped.nodesOffset + (static_cast<std::size_t>(child) * 8) + 4) !=
            node) {
      return -1;
    }
    node = child;
  }
  return node;
}

void SuggestionEngine::MappedTerminalSuggestions(const MappedLexicon &mapped, std::uint32_t node,
                                                 double bonus, std::vector<Suggestion> &results,
                                                 std::size_t maxResults) {
  std::size_t lo = 0;
  std::size_t hi = mapped.terminalCount;
  while (lo < hi) {
    const std::size_t mid = (lo + hi) / 2;
    if (ReadU32(mapped.data, mapped.terminalsOffset + (mid * 8)) < node) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  if (lo >= mapped.terminalCount ||
      ReadU32(mapped.data, mapped.terminalsOffset + (lo * 8)) != node) {
    return;
  }
  const std::uint32_t start = ReadU32(mapped.data, mapped.terminalsOffset + (lo * 8) + 4);
  const std::uint32_t end = lo + 1 < mapped.terminalCount
                                ? ReadU32(mapped.data, mapped.terminalsOffset + ((lo + 1) * 8) + 4)
                                : mapped.entryCount;
  for (std::uint32_t i = start; i < end; ++i) {
    const std::uint32_t packed =
        ReadU32(mapped.data, mapped.entriesOffset + (static_cast<std::size_t>(i) * 4U));
    const double score = bonus + (static_cast<double>(packed >> 24U) / 255.0 * mapped.maxScore);
    OfferSuggestion(results,
                    Suggestion{.text = MappedPoolString(mapped, packed & 0xffffffU),
                               .score = score},
                    maxResults);
  }
}

std::vector<Suggestion> SuggestionEngine::MappedComplete(const MappedLexicon &mapped,
                                                         const std::string &prefix,
                                                         std::size_t maxResults) {
  std::vector<Suggestion> results;
  maxResults = ClampTopK(maxResults);
  const std::int64_t start = MappedWalk(mapped, prefix);
  if (start < 0) {
    return results;
  }
  // Depth-first over the double-array subtree, bounded like the
  // in-memory trie walk.
  std::vector<std::pair<std::uint32_t, bool>> stack{{static_cast<std::uint32_t>(start), true}};
  std::size_t visited = 0;
  while (!stack.empty() && visited < kMaxPrefixNodesVisited) {
    const auto [node, exactLevel] = stack.back();
    stack.pop_back();
    ++visited;
    MappedTerminalSuggestions(mapped, node, exactLevel ? 1000.0 : 0.0, results, maxResults);
    const std::int32_t base =
        ReadI32(mapped.data, mapped.nodesOffset + (static_cast<std::size_t>(node) * 8));
    if (base <= 0) {
      continue;
    }
    for (int code = 1; code <= 28; ++code) {
      const std::int64_t child = static_cast<std::int64_t>(base) + code;
      if (child >= 0 && std::cmp_less(child, mapped.nodeCount) &&
          ReadI32(mapped.data, mapped.nodesOffset + (static_cast<std::size_t>(child) * 8) + 4) ==
              static_cast<std::int32_t>(node)) {
        stack.emplace_back(static_cast<std::uint32_t>(child), false);
      }
    }
  }
  SortSuggestions(results, maxResults);
  return results;
}

std::vector<Suggestion> SuggestionEngine::MappedCorrect(const MappedLexicon &mapped,
                                                        const std::string &input,
                                                        std::size_t maxResults) {
  std::vector<Suggestion> results;
  maxResults = ClampTopK(maxResults);
  for (const auto &[key, cost] : CorrectionVariants(input)) {
    const std::int64_t node = MappedWalk(mapped, key);
    if (node < 0) {
      continue;
    }
    MappedTerminalSuggestions(mapped, static_cast<std::uint32_t>(node),
                              (cost == 0.0 ? 1000.0 : 0.0) - cost, results, maxResults);
  }
  SortSuggestions(results, maxResults);
  return results;
}

} // namespace suborno::engine
