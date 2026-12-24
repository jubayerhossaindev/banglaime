// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_ENGINE_SUGGESTION_ENGINE_H
#define SUBORNO_ENGINE_SUGGESTION_ENGINE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace suborno::engine {

// One ranked result from the suggestion layer. Higher scores are better;
// scores are only comparable within a single query.
struct Suggestion {
  std::string text;
  double score = 0.0;
};

// A Roman spelling paired with the Bangla word it should suggest.
// Frequency is a corpus count (or any positive relative weight) and is
// used only for ranking.
struct LexiconEntry {
  std::string roman;
  std::string bangla;
  std::uint32_t frequency = 1;
};

// A small weighted finite-state transducer with non-negative arc weights,
// decoded with Dijkstra n-best search. Input label '\0' is an epsilon arc
// (consumes no input). This is Suborno's own clean-room runtime: it covers
// exactly the decode the suggestion layer needs, so no external FST
// library (OpenFST or similar) is required at build or run time.
//
// A transducer is built once (AddArc/SetFinal) and then decoded many
// times. Decode is const and safe to call concurrently; building is not.
class WeightedTransducer {
public:
  struct Arc {
    int from = 0;
    int to = 0;
    char input = '\0';
    std::string output;
    double weight = 0.0;
    // When non-empty, this multi-character label is consumed instead
    // of the single character above (joint-sequence WFST arcs).
    std::string inputText;
  };

  explicit WeightedTransducer(int startState = 0);

  // Returns false (and changes nothing) for a negative or non-finite
  // weight, because Dijkstra decoding requires non-negative weights.
  bool AddArc(Arc arc);
  bool SetFinal(int state, double weight);
  // Sorts each (state, first-byte) arc list by weight so beam decode
  // can take only the cheapest matching arcs. Call after building.
  void Finalize();

  // Best distinct outputs for the whole input, best first. At most
  // maxResults are returned (clamped to 1024); the search expands at
  // most maxExpansions paths (clamped to 200000) so a pathological
  // model or limit cannot stall a keystroke.
  std::vector<Suggestion> Decode(std::string_view input, std::size_t maxResults,
                                 std::size_t maxExpansions = 20000) const;

  // Position-wise beam decode: at most beamWidth hypotheses (clamped
  // to 4096, results clamped to 1024) survive at each input position
  // (epsilon arcs are closed within a position).
  // This is the keystroke path for large models, where exact Dijkstra
  // n-best is too slow; Decode remains the exact reference.
  std::vector<Suggestion> DecodeBeam(std::string_view input, std::size_t maxResults,
                                     std::size_t beamWidth = 256) const;

  std::size_t ArcCount() const noexcept {
    return arcs_.size();
  }

private:
  int startState_;
  std::vector<Arc> arcs_;
  // Arcs indexed by (from-state, first input byte); byte 0 = epsilon.
  std::unordered_map<std::uint64_t, std::vector<std::size_t>> arcsByFromInput_;
  std::unordered_map<int, double> finalWeights_;
};

// Suggestion layer on top of the rule-based phonetic engines:
//   * prefix completion over a Roman-key trie,
//   * smart correction (edit distance 1 plus common Roman spelling
//     equivalences such as ph/f, sh/s, oo/u),
//   * next-word prediction from bigram/trigram counts with backoff,
//   * export of the lexicon as a WeightedTransducer for n-best decode.
//
// The engine holds no data of its own: callers load a lexicon whose
// provenance and licence they have verified (see
// docs/ENGINE_SUGGESTION.md). Loads are atomic -- a malformed file
// changes nothing. Queries are safe to call concurrently; loads and
// AddLexiconEntry take an exclusive lock.
class SuggestionEngine {
public:
  SuggestionEngine() = default;

  // Lexicon TSV (at most 64 MiB, at most 2M rows, at most 3 fields
  // per line), one entry per line: roman<TAB>bangla[<TAB>frequency].
  // Blank lines and lines starting with '#' are ignored. Roman keys are
  // lower-cased and must be [a-z'-]{1,64}; Bangla text must be valid
  // UTF-8 without control characters. Returns false and keeps the
  // previous lexicon on any malformed line.
  bool LoadLexiconTsv(std::string_view tsv);

  // Next-word TSV (at most 64 MiB, at most 4M rows, at most 4 fields
  // per line): previous<TAB>next<TAB>count for a bigram, or
  // previous2<TAB>previous<TAB>next<TAB>count for a trigram. Same
  // atomic-load and validation rules as the lexicon (words are Bangla
  // UTF-8). Loading replaces both bigram and trigram tables.
  bool LoadNextWordTsv(std::string_view tsv);

  // Adds or merges one entry (duplicate roman+bangla pairs sum their
  // frequencies, saturating). Returns false for an invalid entry.
  bool AddLexiconEntry(LexiconEntry entry);

  // Words whose Roman key starts with the prefix, best first, at most
  // maxResults of them (clamped to 1024; the same clamp applies to
  // Correct and PredictNext). An exact key match always ranks before
  // longer completions of the same word.
  std::vector<Suggestion> Complete(std::string_view romanPrefix, std::size_t maxResults) const;

  // Smart correction: exact matches first, then one-edit neighbours and
  // spelling-equivalence variants, ranked by frequency minus edit cost.
  std::vector<Suggestion> Correct(std::string_view romanInput, std::size_t maxResults) const;

  // Next-word prediction. The two-word form prefers trigram evidence
  // and backs off to the bigram table to fill the list.
  std::vector<Suggestion> PredictNext(std::string_view previousWord, std::size_t maxResults) const;
  std::vector<Suggestion> PredictNext(std::string_view previousWord2, std::string_view previousWord,
                                      std::size_t maxResults) const;

  // The lexicon as a weighted transducer: arcs consume the Roman key,
  // the final arc emits the Bangla word, and the final weight encodes
  // frequency (common words decode cheaper). Decoding a typed word
  // therefore yields its Bangla forms best-first.
  WeightedTransducer BuildTransducer() const;

  // Snapshot of the loaded lexicon (for WFST training and packing).
  std::vector<LexiconEntry> Entries() const;

  // Binary lexicon pack ("SUBDAT1"), built offline from the source
  // TSV: a double-array trie over Roman keys, a front-coded Bangla
  // string pool, and one quantized weight byte per entry.
  // LoadLexiconPack over a span keeps the caller's bytes alive (owner)
  // and answers Complete / Correct directly from them with no parse
  // step and no per-entry allocation. The string_view overload copies the bytes
  // into owned storage first. Packs over 128 MiB are refused before
  // any copy or checksum scan. Loads are atomic: a corrupt or
  // truncated pack changes nothing.
  std::string SerializeLexiconPack() const;
  bool LoadLexiconPack(std::string_view pack);
  bool LoadLexiconPack(std::span<const std::byte> pack, std::shared_ptr<const void> owner);
  bool HasMappedLexicon() const;

  std::size_t LexiconSize() const;
  std::size_t BigramContextCount() const;
  std::size_t TrigramContextCount() const;

private:
  struct TrieNode {
    std::vector<std::pair<char, int>> children;
    std::vector<std::size_t> entries;
    double subtreeBestScore = 0.0; // best entry score at or below here
  };

  struct NextWordTable {
    // context key -> (next word, count) list, plus per-context totals.
    std::unordered_map<std::string, std::vector<std::pair<std::string, std::uint32_t>>> rows;
    std::unordered_map<std::string, std::uint64_t> totals;
  };

  void InsertEntryLocked(LexiconEntry entry);
  const TrieNode *FindNodeLocked(std::string_view romanKey) const;

  // Zero-copy view over an owned SUBDAT1 pack. All offsets are
  // validated at load; queries read straight from the bytes.
  struct MappedLexicon {
    std::shared_ptr<const void> owner;
    const std::byte *data = nullptr;
    std::size_t size = 0;
    std::uint32_t entryCount = 0;
    std::uint32_t nodeCount = 0;
    std::uint32_t poolCount = 0;
    std::uint32_t terminalCount = 0;
    std::size_t nodesOffset = 0;
    std::size_t terminalsOffset = 0;
    std::size_t entriesOffset = 0;
    std::size_t poolBlocksOffset = 0;
    std::size_t poolOffset = 0;
    float maxScore = 0.0F;
  };
  std::shared_ptr<const MappedLexicon> mapped_;
  static std::string MappedPoolString(const MappedLexicon &mapped, std::uint32_t poolIndex);
  static std::int64_t MappedWalk(const MappedLexicon &mapped, std::string_view roman);
  static void MappedTerminalSuggestions(const MappedLexicon &mapped, std::uint32_t node,
                                        double bonus, std::vector<Suggestion> &results,
                                        std::size_t maxResults);
  static std::vector<Suggestion> MappedComplete(const MappedLexicon &mapped,
                                                const std::string &prefix, std::size_t maxResults);
  static std::vector<Suggestion> MappedCorrect(const MappedLexicon &mapped,
                                               const std::string &input, std::size_t maxResults);

  mutable std::shared_mutex gate_;
  std::vector<LexiconEntry> entries_;
  std::vector<double> entryScores_; // log1p(frequency), parallel to entries_
  std::vector<TrieNode> trie_{TrieNode{}};
  std::unordered_map<std::string, std::size_t> entryIndex_;
  NextWordTable bigrams_;
  NextWordTable trigrams_;
};

} // namespace suborno::engine

#endif // SUBORNO_ENGINE_SUGGESTION_ENGINE_H
