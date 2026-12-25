// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_CORE_PHONETIC_WFST_MODEL_H
#define SUBORNO_CORE_PHONETIC_WFST_MODEL_H

#include "SuggestionEngine.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace suborno::engine {

// One Roman/Bangla training pair for the joint-sequence model. Count is
// a corpus frequency (or any positive relative weight).
struct TransliterationPair {
  std::string roman;
  std::string bangla;
  std::uint32_t count = 1;
};

// Clean-room joint-sequence WFST transliteration model.
//
// The method is the published joint-sequence idea used by grapheme-to-
// phoneme research: a word pair is aligned into joint units of
// (Roman chunk, Bangla grapheme cluster), an n-gram model over those
// units is estimated with Witten-Bell smoothing and backoff, and the
// result is compiled into a WeightedTransducer whose arcs consume a
// Roman chunk and emit a Bangla cluster. Decoding is Dijkstra n-best
// search over that transducer, so unseen combinations of seen chunks
// still produce ranked Bangla candidates.
//
// This implementation, its alignment costs, its model format and its
// training data are Suborno's own. No third-party WFST library
// (OpenFST or similar) and no third-party model or dataset is used;
// callers supply pairs whose provenance and licence they have verified
// (see docs/ENGINE_SUGGESTION.md).
class JointSequenceModel {
public:
  JointSequenceModel() = default;

  // Trains from scratch. On any invalid pair the previous model is
  // kept unchanged and false is returned.
  bool Train(std::span<const TransliterationPair> pairs);

  // Ranked Bangla candidates for a Roman input, best first.
  std::vector<Suggestion> Decode(std::string_view romanInput, std::size_t maxResults,
                                 std::size_t maxExpansions = 64) const;

  const WeightedTransducer &Transducer() const noexcept {
    return transducer_;
  }
  std::size_t JointTokenCount() const noexcept {
    return jointTokenCount_;
  }
  std::size_t TrainingPairCount() const noexcept {
    return trainingPairCount_;
  }
  bool IsTrained() const noexcept {
    return trainingPairCount_ > 0;
  }

private:
  WeightedTransducer transducer_{0};
  std::size_t jointTokenCount_ = 0;
  std::size_t trainingPairCount_ = 0;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_WFST_MODEL_H
