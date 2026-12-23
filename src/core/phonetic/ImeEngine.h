// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_CORE_PHONETIC_IME_ENGINE_H
#define SUBORNO_CORE_PHONETIC_IME_ENGINE_H

#include <atomic>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "AvroPhonetic.h"
#include "BornoPhonetic.h"
#include "Dictionary.h"
#include "FixedLayouts.h"
#include "KhiproEngine.h"
#include "SuggestionEngine.h"
#include "Types.h"
#include "WfstModel.h"

namespace suborno::engine {

class ImeEngine {
public:
  // Hard cap on the candidate list. Number keys 1-6 select from it, so
  // every shown candidate stays reachable from the keyboard.
  static constexpr size_t kMaxCandidates = 6;

  ImeEngine();
  ~ImeEngine();
  ImeEngine(const ImeEngine &) = delete;
  ImeEngine &operator=(const ImeEngine &) = delete;

  bool LoadAutoCorrectDictionary(const std::string &path);
  bool LoadKhiproSpec(const std::string &mimPath);
  // Loads the suggestion lexicon/next-word tables (TSV text) and trains
  // the joint-sequence WFST from the lexicon pairs. Atomic: on failure
  // the previous suggestion data (if any) stays in effect.
  bool LoadSuggestionData(std::string_view lexiconTsv, std::string_view nextWordTsv);
  // Runtime path: binary lexicon pack (SUBDAT1) plus the next-word
  // table. The owner keeps the pack bytes alive. Lexicon/next-word
  // suggestions work immediately; WFST training runs on a background
  // thread so TSF activation never blocks the host app's UI thread
  // (training on the full lexicon takes seconds). WFST candidates join
  // in once WfstReady() is true.
  bool LoadSuggestionPack(std::span<const std::byte> lexiconPack, std::shared_ptr<const void> owner,
                          std::string_view nextWordTsv);
  bool WfstReady() const noexcept {
    return wfstReady_.load(std::memory_order_acquire);
  }
  bool HasSuggestionData() const noexcept {
    return suggestion_ != nullptr && suggestion_->LexiconSize() > 0;
  }
  const SuggestionEngine *Suggestions() const noexcept {
    return suggestion_.get();
  }
  const JointSequenceModel &Wfst() const noexcept {
    return wfst_;
  }
  AutoCorrectDictionary &Dictionary() noexcept {
    return dict_;
  }
  const AutoCorrectDictionary &Dictionary() const noexcept {
    return dict_;
  }
  bool IsKhiproLoaded() const noexcept {
    return khipro_.IsLoaded();
  }

  void SetSettings(const SettingsState &settings);
  const SettingsState &GetSettings() const noexcept {
    return settings_;
  }

  // Safe layout/IME switching: commits active composition before switching so no text is lost.
  CompositionUpdate ToggleImeEnabled();
  CompositionUpdate CycleEnabledLayout();
  CompositionUpdate SwitchToLayout(LayoutId layout);

  // Key processing during active session
  CompositionUpdate ProcessChar(char asciiChar);
  CompositionUpdate ProcessBackspace();
  CompositionUpdate ProcessCancel(); // Ctrl+Backspace or Esc: discards composition
  CompositionUpdate ProcessCommit(); // Enter/Space/Focus loss: commits composition
  CompositionUpdate SelectCandidate(size_t index);

  // Candidate choice & next-word prediction learning
  void RecordCandidateChoice(std::string_view rawKeys, std::string_view chosenUtf8);
  void SetLearntChoices(std::unordered_map<std::string, std::string> choices);
  const std::unordered_map<std::string, std::string> &LearntChoices() const noexcept {
    return learntChoices_;
  }
  void ClearLearntWords();
  void ClearCandidateChoices();
  // Drop learnt choices that conflict with current dictionary entries and
  // return their keys. Called after a dictionary reload caused by an
  // explicit user edit, so an updated rule is not shadowed by the stale
  // learnt value for the same key.
  std::vector<std::string> PruneLearntChoicesConflictingWithDictionary();
  std::vector<std::string> PredictNextWords(std::string_view previousWordUtf8) const;
  const std::string &LastCommittedWord() const noexcept {
    return lastCommittedWord_;
  }

  // Direct conversion helpers
  std::string ConvertString(std::string_view input, bool withAutoCorrect = true) const;
  std::vector<std::string> BuildCandidates() const;

  bool IsComposing() const noexcept {
    return !rawKeys_.empty();
  }
  const std::string &RawKeys() const noexcept {
    return rawKeys_;
  }

private:
  CompositionUpdate BuildUpdate(bool handled) const;

  SettingsState settings_;
  AutoCorrectDictionary dict_;
  KhiproEngine khipro_;
  std::unique_ptr<SuggestionEngine> suggestion_;
  JointSequenceModel wfst_;
  std::thread wfstTrainThread_;
  std::atomic<bool> wfstReady_{false};
  std::string rawKeys_;
  std::string lastCommittedWord_;
  std::unordered_map<std::string, std::string> learntChoices_;
  std::unordered_map<std::string, std::vector<std::string>> learntNextWords_;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_IME_ENGINE_H
