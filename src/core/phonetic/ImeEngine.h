// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_CORE_PHONETIC_IME_ENGINE_H
#define SUBORNO_CORE_PHONETIC_IME_ENGINE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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
  // Hard cap on the candidate list. The user chooses 6 or 9 in
  // Settings; number keys 1-9 select, so every shown candidate stays
  // reachable from the keyboard.
  static constexpr size_t kMaxCandidates = 9;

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
  bool WfstReady() const;
  bool HasSuggestionData() const noexcept {
    return suggestion_ != nullptr && suggestion_->LexiconSize() > 0;
  }
  const SuggestionEngine *Suggestions() const noexcept {
    return suggestion_.get();
  }
  // Immutable snapshot of the published WFST model (never null; an
  // untrained model before training publishes). Holding the shared_ptr
  // keeps that exact model alive and unchanged across a reload, so
  // readers never race the background training thread.
  std::shared_ptr<const JointSequenceModel> Wfst() const;
  AutoCorrectDictionary &Dictionary() noexcept {
    return dict_;
  }
  const AutoCorrectDictionary &Dictionary() const noexcept {
    return dict_;
  }
  bool IsKhiproLoaded() const noexcept {
    return khipro_.IsLoaded();
  }

  // Applies new settings to the *next* composition. A composition
  // already in progress keeps the layout/typing-style/auto-correct
  // snapshot it started with (see compositionSettings_ below), so a
  // settings reload from the Top Bar, Settings window or registry
  // watcher can never reinterpret keys the user already typed; the
  // displayed candidate stays the one that will commit.
  void SetSettings(const SettingsState &settings);
  const SettingsState &GetSettings() const noexcept {
    return settings_;
  }
  // Layout the active composition is being typed in. Differs from
  // GetSettings().currentLayout only between a mid-composition
  // SetSettings and the end of that composition; persistence of a
  // learnt choice must scope by this layout, not the new one.
  LayoutId CompositionLayout() const noexcept {
    return compositionSettings_.has_value() ? compositionSettings_->currentLayout
                                            : settings_.currentLayout;
  }

  // Safe layout/IME switching: commits active composition before switching so no text is lost.
  CompositionUpdate ToggleImeEnabled();
  CompositionUpdate CycleEnabledLayout();
  // SwitchToLayout rejects an unknown LayoutId (handled=false, composition
  // and current layout untouched). A known layout that was not enabled is
  // enabled by the explicit switch, keeping currentLayout in enabledLayouts.
  CompositionUpdate SwitchToLayout(LayoutId layout);

  // Key processing during active session
  CompositionUpdate ProcessChar(char asciiChar);
  CompositionUpdate ProcessBackspace();
  CompositionUpdate ProcessCancel(); // Ctrl+Backspace or Esc: discards composition
  CompositionUpdate ProcessCommit(); // Enter/Space/Focus loss: commits composition
  // Selects candidates[index]. An out-of-range index (stale candidate
  // window, raced click, bad caller) is a no-op: handled=false, nothing
  // committed or learnt, composition left exactly as displayed. It must
  // never silently fall back to committing the primary conversion.
  CompositionUpdate SelectCandidate(size_t index);

  // Candidate choice & next-word prediction learning. A learnt choice is
  // scoped to the layout it was recorded in: the same raw keys mean
  // different text in another layout, so a choice learnt in one layout
  // must never be promoted in another. LearntChoices() therefore exposes
  // layout-scoped storage keys ("layout=<id>:<rawKeys>", see
  // LearntChoiceStorageKey in Types.h) that persistence must store
  // verbatim. SetLearntChoices() also accepts legacy unscoped raw keys
  // (saved before layout isolation), binding them to legacyBindingLayout
  // -- the layout active at load -- instead of leaking them into every
  // layout; an already-scoped entry for the same layout and raw keys
  // always wins over a legacy entry bound to it.
  void RecordCandidateChoice(std::string_view rawKeys, std::string_view chosenUtf8);
  void SetLearntChoices(const std::unordered_map<std::string, std::string> &choices);
  void SetLearntChoices(const std::unordered_map<std::string, std::string> &choices,
                        LayoutId legacyBindingLayout);
  const std::unordered_map<std::string, std::string> &LearntChoices() const noexcept {
    return learntChoices_;
  }
  void ClearLearntWords();
  void ClearCandidateChoices();
  // Drop learnt choices that conflict with current dictionary entries and
  // return their storage keys, so persistence can delete exactly those
  // rows. The auto-correct dictionary only feeds the phonetic layouts,
  // so a choice learnt in a fixed layout is never pruned by a dictionary
  // edit. Called after a dictionary reload caused by an explicit user
  // edit, so an updated rule is not shadowed by the stale learnt value
  // for the same key.
  std::vector<std::string> PruneLearntChoicesConflictingWithDictionary();
  std::vector<std::string> PredictNextWords(std::string_view previousWordUtf8) const;
  const std::string &LastCommittedWord() const noexcept {
    return lastCommittedWord_;
  }

  // Direct conversion helpers (current settings, not the composition
  // snapshot: previews and tools convert arbitrary text).
  std::string ConvertString(std::string_view input, bool withAutoCorrect = true) const;
  // Primary conversion of the active composition under its snapshot
  // settings; empty when not composing. Hosts that must materialise the
  // composition text themselves use this, never ConvertString(RawKeys()),
  // which would reinterpret the keys under newer settings.
  std::string ConvertActiveComposition() const;
  std::vector<std::string> BuildCandidates() const;

  bool IsComposing() const noexcept {
    return !rawKeys_.empty();
  }
  const std::string &RawKeys() const noexcept {
    return rawKeys_;
  }

private:
  CompositionUpdate BuildUpdate(bool handled) const;
  // Ends the active composition by committing the candidate the user
  // sees first (learnt choice ahead of the auto-correct primary),
  // exactly as ProcessCommit does; empty when not composing. Every
  // path that ends a composition without an explicit candidate pick
  // (commit, layout switch/cycle, IME toggle) goes through here so
  // the displayed text is never silently replaced by the primary
  // conversion. Also records next-word learning and clears state.
  std::string CommitDisplayedComposition();
  void LearnNextWord(const std::string &committedUtf8);
  // Settings governing the active composition: the snapshot taken when
  // its first key arrived, or the current settings when not composing.
  const SettingsState &CompositionSettings() const noexcept {
    return compositionSettings_.has_value() ? *compositionSettings_ : settings_;
  }
  void ClearComposition() noexcept {
    rawKeys_.clear();
    compositionSettings_.reset();
  }
  std::string ConvertWithSettings(const SettingsState &settings, std::string_view input,
                                  bool withAutoCorrect) const;
  void RecordCandidateChoice(LayoutId layout, std::string_view rawKeys,
                             std::string_view chosenUtf8);

  // Publication slot for the background-trained WFST model. The slot is
  // shared with the detached training thread, so neither a reload nor
  // ~ImeEngine ever joins (and stalls on) training: bumping the
  // generation invalidates any in-flight publish, and a late publish
  // into an orphaned slot is dropped by the generation check.
  struct WfstSlot {
    std::mutex mutex;
    std::shared_ptr<const JointSequenceModel> model;
    std::uint64_t generation = 0;
  };
  // Clears the published model and invalidates in-flight training;
  // returns the new generation a training thread must publish under.
  std::uint64_t BeginWfstGeneration();
  std::shared_ptr<const JointSequenceModel> WfstSnapshot() const;
  static void PublishWfst(const std::shared_ptr<WfstSlot> &slot, std::uint64_t generation,
                          std::shared_ptr<const JointSequenceModel> model);

  SettingsState settings_;
  // Snapshot of settings_ taken when the active composition's first key
  // arrived; empty while not composing. Every conversion, candidate and
  // learnt-choice lookup for that composition reads this, never a
  // settings_ replaced mid-word by SetSettings.
  std::optional<SettingsState> compositionSettings_;
  AutoCorrectDictionary dict_;
  KhiproEngine khipro_;
  std::unique_ptr<SuggestionEngine> suggestion_;
  std::shared_ptr<WfstSlot> wfstSlot_ = std::make_shared<WfstSlot>();
  std::string rawKeys_;
  std::string lastCommittedWord_;
  std::unordered_map<std::string, std::string> learntChoices_;
  std::unordered_map<std::string, std::vector<std::string>> learntNextWords_;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_IME_ENGINE_H
