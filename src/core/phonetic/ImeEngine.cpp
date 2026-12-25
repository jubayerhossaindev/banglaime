// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ImeEngine.h"

#include "AvroPhonetic.h"
#include "BornoPhonetic.h"
#include "FixedLayouts.h"
#include "SuggestionEngine.h"
#include "Types.h"
#include "Unicode.h"
#include "WfstModel.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace suborno::engine {

ImeEngine::ImeEngine() = default;

ImeEngine::~ImeEngine() {
  // Never join the training thread: destruction must not stall the host
  // app for the seconds full-lexicon training can take. Invalidating
  // the generation makes the detached thread drop its result; it holds
  // the slot (not this engine) alive until it finishes.
  BeginWfstGeneration();
}

std::uint64_t ImeEngine::BeginWfstGeneration() {
  const std::scoped_lock lock(wfstSlot_->mutex);
  wfstSlot_->model.reset();
  return ++wfstSlot_->generation;
}

std::shared_ptr<const JointSequenceModel> ImeEngine::WfstSnapshot() const {
  const std::scoped_lock lock(wfstSlot_->mutex);
  return wfstSlot_->model;
}

bool ImeEngine::WfstReady() const {
  return WfstSnapshot() != nullptr;
}

std::shared_ptr<const JointSequenceModel> ImeEngine::Wfst() const {
  if (auto snapshot = WfstSnapshot()) {
    return snapshot;
  }
  static const auto kUntrained = std::make_shared<const JointSequenceModel>();
  return kUntrained;
}

// Publishes only if no reload/destruction superseded this training run.
void ImeEngine::PublishWfst(const std::shared_ptr<WfstSlot> &slot, std::uint64_t generation,
                            std::shared_ptr<const JointSequenceModel> model) {
  const std::scoped_lock lock(slot->mutex);
  if (slot->generation == generation) {
    slot->model = std::move(model);
  }
}

namespace {

std::vector<TransliterationPair> LexiconPairs(const SuggestionEngine &suggestion) {
  std::vector<TransliterationPair> pairs;
  pairs.reserve(suggestion.LexiconSize());
  for (const LexiconEntry &entry : suggestion.Entries()) {
    pairs.push_back(TransliterationPair{
        .roman = entry.roman,
        .bangla = entry.bangla,
        .count = entry.frequency,
    });
  }
  return pairs;
}

} // namespace

bool ImeEngine::LoadAutoCorrectDictionary(const std::string &path) {
  return dict_.LoadFromFile(path);
}

bool ImeEngine::LoadKhiproSpec(const std::string &mimPath) {
  return khipro_.LoadFromFile(mimPath);
}

bool ImeEngine::LoadSuggestionPack(std::span<const std::byte> lexiconPack,
                                   std::shared_ptr<const void> owner,
                                   std::string_view nextWordTsv) {
  auto candidate = std::make_unique<SuggestionEngine>();
  if (!candidate->LoadLexiconPack(lexiconPack, std::move(owner)) || candidate->LexiconSize() == 0) {
    return false;
  }
  if (!nextWordTsv.empty() && !candidate->LoadNextWordTsv(nextWordTsv)) {
    return false;
  }
  std::vector<TransliterationPair> pairs = LexiconPairs(*candidate);
  // No join: a previous training run may still be going, and waiting
  // for it would stall the host thread exactly like inline training.
  // The generation bump makes its late publish a no-op instead.
  const std::uint64_t generation = BeginWfstGeneration();
  suggestion_ = std::move(candidate);
  try {
    // Detached and capturing only the shared slot (never `this`), so
    // the engine can be reloaded or destroyed while training runs.
    std::thread([slot = wfstSlot_, generation, pairs = std::move(pairs)] {
      try {
        auto model = std::make_shared<JointSequenceModel>();
        if (model->Train(pairs)) {
          PublishWfst(slot, generation, std::move(model));
        }
      } catch (...) {
        // Training failure (e.g. bad_alloc on a low-RAM host) leaves
        // the WFST unpublished; it must never escape the thread and
        // terminate the host app. Lexicon suggestions keep working.
        // Publish the empty model explicitly (a no-op if a newer
        // generation superseded this run) so the failure state is a
        // deliberate write, not just the absence of one.
        PublishWfst(slot, generation, nullptr);
      }
    }).detach();
  } catch (...) {
    // No background thread available: lexicon/next-word suggestions
    // still work, WFST candidates simply stay off. Never fall back to
    // training inline — that is the activation stall this avoids.
    // The model slot is already cleared; report the load as
    // successful, since only the optional WFST layer is missing.
    return true;
  }
  return true;
}

bool ImeEngine::LoadSuggestionData(std::string_view lexiconTsv, std::string_view nextWordTsv) {
  auto candidate = std::make_unique<SuggestionEngine>();
  if (!candidate->LoadLexiconTsv(lexiconTsv) || candidate->LexiconSize() == 0) {
    return false;
  }
  if (!nextWordTsv.empty() && !candidate->LoadNextWordTsv(nextWordTsv)) {
    return false;
  }
  auto model = std::make_shared<JointSequenceModel>();
  try {
    if (!model->Train(LexiconPairs(*candidate))) {
      return false;
    }
  } catch (...) {
    // Same contract as a Train() failure: previous data stays in
    // effect, the exception never reaches the host app.
    return false;
  }
  // No join of any in-flight background training; the generation bump
  // stops its stale result from overwriting this synchronous publish.
  const std::uint64_t generation = BeginWfstGeneration();
  suggestion_ = std::move(candidate);
  PublishWfst(wfstSlot_, generation, std::move(model));
  return true;
}

void ImeEngine::SetSettings(const SettingsState &settings) {
  settings_ = settings;
  ClampSettings(settings_);
}

void ImeEngine::LearnNextWord(const std::string &committedUtf8) {
  if (!CompositionSettings().nextWordPrediction || lastCommittedWord_.empty() ||
      committedUtf8.empty() || lastCommittedWord_ == committedUtf8) {
    return;
  }
  auto &vec = learntNextWords_[lastCommittedWord_];
  vec.erase(std::ranges::remove(vec, committedUtf8).begin(), vec.end());
  vec.insert(vec.begin(), committedUtf8);
  if (vec.size() > 5) {
    vec.resize(5);
  }
}

std::string ImeEngine::CommitDisplayedComposition() {
  if (rawKeys_.empty()) {
    return {};
  }
  // BuildCandidates ranks the learnt choice first and reads the
  // composition's own settings snapshot, so a settings reload since
  // the first key cannot change what these keys mean or which
  // candidate was displayed.
  const auto candidates = BuildCandidates();
  std::string committed = candidates.empty()
                              ? ConvertWithSettings(CompositionSettings(), rawKeys_, true)
                              : candidates.front();
  LearnNextWord(committed);
  lastCommittedWord_ = committed;
  ClearComposition();
  return committed;
}

CompositionUpdate ImeEngine::ToggleImeEnabled() {
  CompositionUpdate upd;
  upd.committedUtf8 = CommitDisplayedComposition();
  settings_.imeEnabled = !settings_.imeEnabled;
  upd.handled = true;
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::CycleEnabledLayout() {
  CompositionUpdate upd;
  upd.committedUtf8 = CommitDisplayedComposition();
  if (!settings_.enabledLayouts.empty()) {
    auto it = std::ranges::find(settings_.enabledLayouts, settings_.currentLayout);
    if (it != settings_.enabledLayouts.end()) {
      ++it;
    }
    if (it == settings_.enabledLayouts.end()) {
      settings_.currentLayout = settings_.enabledLayouts.front();
    } else {
      settings_.currentLayout = *it;
    }
  }
  upd.handled = true;
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::SwitchToLayout(LayoutId layout) {
  // An unknown value (a retired number such as 0 or 4, or anything past
  // Probhat) must never become the current layout: conversion would fall
  // back silently while the corrupt value persisted. Reject it atomically
  // — no commit, no layout change, composition kept exactly as it was.
  if (!IsKnownLayout(layout)) {
    return BuildUpdate(false);
  }
  CompositionUpdate upd;
  upd.committedUtf8 = CommitDisplayedComposition();
  settings_.currentLayout = layout;
  // An explicit switch is a deliberate choice even when the layout was not
  // in the cycle list (the language-bar menu offers every layout), so
  // enable it rather than breaking the invariant ClampSettings enforces:
  // the current layout is always among the enabled layouts. Without this,
  // the next settings save/load would silently snap back to another layout.
  if (std::ranges::find(settings_.enabledLayouts, layout) == settings_.enabledLayouts.end()) {
    settings_.enabledLayouts.push_back(layout);
  }
  upd.handled = true;
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::ProcessChar(char asciiChar) {
  if (rawKeys_.empty()) {
    if (!settings_.imeEnabled) {
      CompositionUpdate upd;
      upd.handled = false;
      return upd;
    }
    // First key of a new composition: freeze the settings that give
    // these keys their meaning until the composition ends.
    compositionSettings_ = settings_;
  }
  // Mid-composition keys keep composing under the snapshot even if a
  // settings reload has since turned the IME off or switched layout;
  // the new settings take over from the next composition.
  rawKeys_.push_back(asciiChar);
  return BuildUpdate(true);
}

CompositionUpdate ImeEngine::ProcessBackspace() {
  if (rawKeys_.empty()) {
    CompositionUpdate upd;
    upd.handled = false;
    return upd;
  }
  rawKeys_.pop_back();
  if (rawKeys_.empty()) {
    // Composition erased: the next key starts a fresh one under the
    // current settings, not the erased word's snapshot.
    compositionSettings_.reset();
  }
  return BuildUpdate(true);
}

CompositionUpdate ImeEngine::ProcessCancel() {
  CompositionUpdate upd;
  upd.handled = !rawKeys_.empty();
  ClearComposition();
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::ProcessCommit() {
  CompositionUpdate upd;
  upd.handled = !rawKeys_.empty();
  upd.committedUtf8 = CommitDisplayedComposition();
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::SelectCandidate(size_t index) {
  CompositionUpdate upd;
  if (rawKeys_.empty()) {
    return upd;
  }
  const auto candidates = BuildCandidates();
  if (index >= candidates.size()) {
    // No such candidate was ever displayed: commit nothing, learn
    // nothing, keep the composition exactly as it is.
    return BuildUpdate(false);
  }
  upd.committedUtf8 = candidates[index];
  if (!upd.committedUtf8.empty()) {
    RecordCandidateChoice(CompositionLayout(), rawKeys_, upd.committedUtf8);
    LearnNextWord(upd.committedUtf8);
    lastCommittedWord_ = upd.committedUtf8;
  }
  ClearComposition();
  upd.handled = true;
  upd.composing = false;
  return upd;
}

namespace {

// A learnt choice is persisted as one TSV row ("<storageKey>\t<chosen>"),
// so neither side may contain the row's own separators. Typed raw keys
// and committed candidates never do; anything that does arrived through
// a corrupt or hand-edited store and is dropped rather than written back
// as a row that would split into a different key on the next load.
bool IsPersistableLearntChoiceField(std::string_view field) noexcept {
  return !field.empty() && field.find_first_of("\t\r\n") == std::string_view::npos;
}

} // namespace

void ImeEngine::RecordCandidateChoice(std::string_view rawKeys, std::string_view chosenUtf8) {
  RecordCandidateChoice(settings_.currentLayout, rawKeys, chosenUtf8);
}

void ImeEngine::RecordCandidateChoice(LayoutId layout, std::string_view rawKeys,
                                      std::string_view chosenUtf8) {
  if (!IsPersistableLearntChoiceField(rawKeys) || !IsPersistableLearntChoiceField(chosenUtf8)) {
    return;
  }
  learntChoices_[LearntChoiceStorageKey(layout, rawKeys)] =
      unicode::NormalizeNuktaFormsUtf8(chosenUtf8);
}

void ImeEngine::SetLearntChoices(const std::unordered_map<std::string, std::string> &choices) {
  SetLearntChoices(choices, settings_.currentLayout);
}

void ImeEngine::SetLearntChoices(const std::unordered_map<std::string, std::string> &choices,
                                 LayoutId legacyBindingLayout) {
  if (!IsKnownLayout(legacyBindingLayout)) {
    legacyBindingLayout = LayoutId::BornoPhonetic;
  }
  learntChoices_.clear();
  // Two passes so precedence never depends on hash iteration order:
  // legacy unscoped keys bind to the load layout first, then scoped keys
  // (canonicalised, so "layout=01:wifi" and "layout=1:wifi" are one
  // entry) overwrite any legacy entry bound to the same layout and raw
  // keys. The scoped row is the newer, layout-aware record.
  for (const bool scopedPass : {false, true}) {
    for (const auto &[key, chosenUtf8] : choices) {
      if (!IsPersistableLearntChoiceField(key) || !IsPersistableLearntChoiceField(chosenUtf8)) {
        continue;
      }
      const auto parts = ParseLearntChoiceStorageKey(key);
      if (parts.has_value() != scopedPass) {
        continue;
      }
      std::string storageKey = parts.has_value()
                                   ? LearntChoiceStorageKey(parts->layout, parts->rawKeys)
                                   : LearntChoiceStorageKey(legacyBindingLayout, key);
      learntChoices_[std::move(storageKey)] = unicode::NormalizeNuktaFormsUtf8(chosenUtf8);
    }
  }
}

void ImeEngine::ClearLearntWords() {
  learntNextWords_.clear();
  lastCommittedWord_.clear();
}

void ImeEngine::ClearCandidateChoices() {
  learntChoices_.clear();
}

std::vector<std::string> ImeEngine::PruneLearntChoicesConflictingWithDictionary() {
  std::vector<std::string> removed;
  for (auto it = learntChoices_.begin(); it != learntChoices_.end();) {
    // The dictionary is keyed by raw keys and only feeds the phonetic
    // layouts: look the raw part up, and never prune a fixed layout's
    // choice because a phonetic rule changed. (An unscoped entry cannot
    // survive SetLearntChoices, but if one ever appears it shadowed the
    // dictionary globally, so it is pruned under its own key.)
    const auto parts = ParseLearntChoiceStorageKey(it->first);
    const std::string_view rawKeys =
        parts.has_value() ? parts->rawKeys : std::string_view(it->first);
    std::string dictionaryValue;
    if ((!parts.has_value() || IsPhoneticLayout(parts->layout)) &&
        dict_.Lookup(rawKeys, dictionaryValue) &&
        unicode::NormalizeNuktaFormsUtf8(dictionaryValue) != it->second) {
      removed.push_back(it->first);
      it = learntChoices_.erase(it);
    } else {
      ++it;
    }
  }
  return removed;
}

std::vector<std::string> ImeEngine::PredictNextWords(std::string_view previousWordUtf8) const {
  if (!settings_.nextWordPrediction || previousWordUtf8.empty()) {
    return {};
  }
  std::vector<std::string> predictions;
  const auto it = learntNextWords_.find(std::string(previousWordUtf8));
  if (it != learntNextWords_.end() && !it->second.empty()) {
    predictions = it->second;
  } else if (settings_.suggestionCandidates && HasSuggestionData()) {
    for (const Suggestion &suggestion : suggestion_->PredictNext(previousWordUtf8, 5)) {
      predictions.push_back(suggestion.text);
    }
    if (predictions.empty() && previousWordUtf8 == "আমি") {
      predictions = {"বাংলায়", "ভালো", "তোমাকে", "বাড়ি"};
    } else if (predictions.empty() && previousWordUtf8 == "আমার") {
      predictions = {"সোনার", "বাংলা", "দেশ", "নাম"};
    } else if (predictions.empty() && previousWordUtf8 == "বাংলা") {
      predictions = {"ভাষা", "লিখছি", "টাইপ", "সফটওয়্যার"};
    } else if (predictions.empty() && previousWordUtf8 == "শুভ") {
      predictions = {"সকাল", "রাত্রি", "সন্ধ্যা", "জন্মদিন"};
    }
  } else if (previousWordUtf8 == "আমি") {
    // Built-in lightweight deterministic Bengali bigram suggestions
    predictions = {"বাংলায়", "ভালো", "তোমাকে", "বাড়ি"};
  } else if (previousWordUtf8 == "আমার") {
    predictions = {"সোনার", "বাংলা", "দেশ", "নাম"};
  } else if (previousWordUtf8 == "বাংলা") {
    predictions = {"ভাষা", "লিখছি", "টাইপ", "সফটওয়্যার"};
  } else if (previousWordUtf8 == "শুভ") {
    predictions = {"সকাল", "রাত্রি", "সন্ধ্যা", "জন্মদিন"};
  }
  for (std::string &word : predictions) {
    word = unicode::NormalizeNuktaFormsUtf8(word);
  }
  return predictions;
}

std::string ImeEngine::ConvertString(std::string_view input, bool withAutoCorrect) const {
  // Direct conversion helper: always the current settings. Composition
  // paths use ConvertWithSettings with the composition snapshot instead.
  return ConvertWithSettings(settings_, input, withAutoCorrect);
}

std::string ImeEngine::ConvertActiveComposition() const {
  return ConvertWithSettings(CompositionSettings(), rawKeys_, true);
}

std::string ImeEngine::ConvertWithSettings(const SettingsState &settings, std::string_view input,
                                           bool withAutoCorrect) const {
  if (input.empty()) {
    return "";
  }
  const bool useAc = withAutoCorrect && settings.phoneticAutoCorrect;
  std::string converted;
  switch (settings.currentLayout) {
  case LayoutId::BornoPhonetic:
    converted = BornoPhonetic::Convert(input, &dict_, useAc);
    break;
  case LayoutId::AvroPhonetic:
    converted = AvroPhonetic::Convert(input, &dict_, useAc);
    break;
  case LayoutId::Khipro:
    converted = khipro_.Convert(input);
    break;
  case LayoutId::National:
    converted = FixedLayouts::ConvertNational(input, settings.typingStyle);
    break;
  case LayoutId::Probhat:
    converted = FixedLayouts::ConvertProbhat(input, settings.typingStyle);
    break;
  default:
    converted = BornoPhonetic::Convert(input, &dict_, useAc);
    break;
  }
  // Layout parsers keep upstream parity (precomposed য়/ড়/ঢ়); product output
  // is NFC for every layout. See unicode::NormalizeNuktaFormsUtf8.
  return unicode::NormalizeNuktaFormsUtf8(converted);
}

std::vector<std::string> ImeEngine::BuildCandidates() const {
  std::vector<std::string> candidates;
  if (rawKeys_.empty()) {
    return candidates;
  }
  // The composition's snapshot, not a settings_ replaced mid-word.
  const SettingsState &settings = CompositionSettings();
  const size_t candidateLimit = settings.candidateCount == 9 ? kMaxCandidates : size_t{6};
  candidates.reserve(candidateLimit);

  // ConvertWithSettings output is already normalized; only learnt choices
  // (persisted by older builds in precomposed form) need the pass.
  const auto pushUnique = [&](const std::string &rawItem, bool alreadyNormalized = false) {
    const std::string item =
        alreadyNormalized ? rawItem : unicode::NormalizeNuktaFormsUtf8(rawItem);
    if (!item.empty() && candidates.size() < candidateLimit &&
        std::ranges::find(candidates, item) == candidates.end()) {
      candidates.push_back(item);
    }
  };

  // Ranking: learnt choice > exact rule conversion (auto-correct
  // primary, then direct phonetic) > dictionary prefix completions >
  // raw keys. The first entry is unchanged from the previous
  // three-candidate behavior, so commit-on-space is unaffected. Only
  // this layout's learnt choice is consulted: a choice learnt under
  // another layout for the same raw keys must not leak in here.
  if (const auto it = learntChoices_.find(LearntChoiceStorageKey(settings.currentLayout, rawKeys_));
      it != learntChoices_.end()) {
    pushUnique(it->second);
  }

  const std::string primary = ConvertWithSettings(settings, rawKeys_, true);
  pushUnique(primary, true);

  if (IsPhoneticLayout(settings.currentLayout)) {
    const std::string direct = ConvertWithSettings(settings, rawKeys_, false);
    pushUnique(direct, true);

    // Dictionary prefix completions: entries whose key extends the raw
    // keys (e.g. "wi" -> "wifi"), shown as their full conversion.
    // Skipped for a single typed character (too noisy), when the user
    // disabled auto-correct (the dictionary is the auto-correct
    // dictionary), and for non-alphanumeric input such as emoticon
    // keys. One slot is reserved for the raw keys below, so the raw
    // escape hatch is never pushed out of the list.
    // Suggestion layer: lexicon correction/completion and WFST n-best
    // fill slots below learnt + rule conversion. They can never
    // displace the primary conversion, so a wrong suggestion is a
    // visible alternative, not a silent autocorrect (false-correction
    // guard). One slot stays reserved for the raw keys.
    const bool plainSuggestionInput =
        rawKeys_.size() >= 2 && std::ranges::all_of(rawKeys_, [](unsigned char c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        });
    if (settings.suggestionCandidates && plainSuggestionInput && HasSuggestionData()) {
      std::string lowered = rawKeys_;
      for (char &c : lowered) {
        if (c >= 'A' && c <= 'Z') {
          c = static_cast<char>(c - 'A' + 'a');
        }
      }
      for (const Suggestion &suggestion : suggestion_->Correct(lowered, candidateLimit)) {
        if (candidates.size() + 1 >= candidateLimit) {
          break;
        }
        pushUnique(suggestion.text);
      }
      // Snapshot first, decode outside the slot lock: the immutable
      // model stays alive for the whole decode even if a reload
      // publishes a newer one concurrently.
      const auto wfst = WfstSnapshot();
      const std::vector<Suggestion> wfstSuggestions =
          wfst ? wfst->Decode(lowered, candidateLimit) : std::vector<Suggestion>{};
      for (const Suggestion &suggestion : wfstSuggestions) {
        if (candidates.size() + 1 >= candidateLimit) {
          break;
        }
        pushUnique(suggestion.text);
      }
      for (const Suggestion &suggestion : suggestion_->Complete(lowered, candidateLimit)) {
        if (candidates.size() + 1 >= candidateLimit) {
          break;
        }
        pushUnique(suggestion.text);
      }
    }

    const bool plainWordPrefix =
        rawKeys_.size() >= 2 && std::ranges::all_of(rawKeys_, [](unsigned char c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        });
    if (settings.phoneticAutoCorrect && plainWordPrefix && candidates.size() + 1 < candidateLimit) {
      // Ask for more keys than there are slots: some convert to a
      // candidate already listed and are dropped as duplicates.
      constexpr size_t kPrefixKeysToConsider = 16;
      for (const std::string &key : dict_.FindKeysWithPrefix(rawKeys_, kPrefixKeysToConsider)) {
        if (candidates.size() + 1 >= candidateLimit) {
          break;
        }
        const bool plainKey = std::ranges::all_of(key, [](unsigned char c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        });
        if (plainKey) {
          pushUnique(ConvertWithSettings(settings, key, true), true);
        }
      }
    }
    pushUnique(rawKeys_);
  }
  return candidates;
}

CompositionUpdate ImeEngine::BuildUpdate(bool handled) const {
  CompositionUpdate upd;
  upd.handled = handled;
  upd.composing = !rawKeys_.empty();
  upd.rawKeysUtf8 = rawKeys_;
  if (!rawKeys_.empty()) {
    const auto cands = BuildCandidates();
    upd.composedUtf8 =
        cands.empty() ? ConvertWithSettings(CompositionSettings(), rawKeys_, true) : cands.front();
    upd.candidatesUtf8 = cands;
  }
  return upd;
}

} // namespace suborno::engine
