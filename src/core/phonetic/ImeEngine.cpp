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
#include <atomic>
#include <cstddef>
#include <memory>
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
  if (wfstTrainThread_.joinable()) {
    wfstTrainThread_.join();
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
  if (wfstTrainThread_.joinable()) {
    wfstTrainThread_.join();
  }
  // From here until the training thread publishes, BuildCandidates must
  // not read wfst_: it checks wfstReady_ first, and load/build both run
  // on the host thread, so clearing the flag before spawning is enough.
  wfstReady_.store(false, std::memory_order_release);
  suggestion_ = std::move(candidate);
  wfst_ = JointSequenceModel{};
  try {
    wfstTrainThread_ = std::thread([this, pairs = std::move(pairs)] mutable {
      JointSequenceModel model;
      if (model.Train(pairs)) {
        wfst_ = std::move(model);
        wfstReady_.store(true, std::memory_order_release);
      }
    });
  } catch (...) {
    // No background thread available: lexicon/next-word suggestions
    // still work, WFST candidates simply stay off. Never fall back to
    // training inline — that is the activation stall this avoids.
    // Enforce the degraded state explicitly and report the load as
    // successful, since only the optional WFST layer is missing.
    wfst_ = JointSequenceModel{};
    wfstReady_.store(false, std::memory_order_release);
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
  JointSequenceModel model;
  if (!model.Train(LexiconPairs(*candidate))) {
    return false;
  }
  if (wfstTrainThread_.joinable()) {
    wfstTrainThread_.join();
  }
  suggestion_ = std::move(candidate);
  wfst_ = std::move(model);
  wfstReady_.store(true, std::memory_order_release);
  return true;
}

void ImeEngine::SetSettings(const SettingsState &settings) {
  settings_ = settings;
  ClampSettings(settings_);
}

CompositionUpdate ImeEngine::ToggleImeEnabled() {
  CompositionUpdate upd;
  if (!rawKeys_.empty()) {
    upd.committedUtf8 = ConvertString(rawKeys_, true);
    lastCommittedWord_ = upd.committedUtf8;
    rawKeys_.clear();
  }
  settings_.imeEnabled = !settings_.imeEnabled;
  upd.handled = true;
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::CycleEnabledLayout() {
  CompositionUpdate upd;
  if (!rawKeys_.empty()) {
    upd.committedUtf8 = ConvertString(rawKeys_, true);
    lastCommittedWord_ = upd.committedUtf8;
    rawKeys_.clear();
  }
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
  CompositionUpdate upd;
  if (!rawKeys_.empty()) {
    upd.committedUtf8 = ConvertString(rawKeys_, true);
    lastCommittedWord_ = upd.committedUtf8;
    rawKeys_.clear();
  }
  settings_.currentLayout = layout;
  upd.handled = true;
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::ProcessChar(char asciiChar) {
  if (!settings_.imeEnabled) {
    CompositionUpdate upd;
    upd.handled = false;
    return upd;
  }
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
  return BuildUpdate(true);
}

CompositionUpdate ImeEngine::ProcessCancel() {
  CompositionUpdate upd;
  upd.handled = !rawKeys_.empty();
  rawKeys_.clear();
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::ProcessCommit() {
  CompositionUpdate upd;
  if (!rawKeys_.empty()) {
    const auto candidates = BuildCandidates();
    upd.committedUtf8 = candidates.empty() ? ConvertString(rawKeys_, true) : candidates.front();
    if (settings_.nextWordPrediction && !lastCommittedWord_.empty() && !upd.committedUtf8.empty() &&
        lastCommittedWord_ != upd.committedUtf8) {
      auto &vec = learntNextWords_[lastCommittedWord_];
      vec.erase(std::ranges::remove(vec, upd.committedUtf8).begin(), vec.end());
      vec.insert(vec.begin(), upd.committedUtf8);
      if (vec.size() > 5) {
        vec.resize(5);
      }
    }
    lastCommittedWord_ = upd.committedUtf8;
    rawKeys_.clear();
    upd.handled = true;
  }
  upd.composing = false;
  return upd;
}

CompositionUpdate ImeEngine::SelectCandidate(size_t index) {
  CompositionUpdate upd;
  if (rawKeys_.empty()) {
    return upd;
  }
  const auto candidates = BuildCandidates();
  if (index < candidates.size()) {
    upd.committedUtf8 = candidates[index];
  } else {
    upd.committedUtf8 = ConvertString(rawKeys_, true);
  }
  if (!upd.committedUtf8.empty()) {
    RecordCandidateChoice(rawKeys_, upd.committedUtf8);
    if (settings_.nextWordPrediction && !lastCommittedWord_.empty() &&
        lastCommittedWord_ != upd.committedUtf8) {
      auto &vec = learntNextWords_[lastCommittedWord_];
      vec.erase(std::ranges::remove(vec, upd.committedUtf8).begin(), vec.end());
      vec.insert(vec.begin(), upd.committedUtf8);
      if (vec.size() > 5) {
        vec.resize(5);
      }
    }
    lastCommittedWord_ = upd.committedUtf8;
  }
  rawKeys_.clear();
  upd.handled = true;
  upd.composing = false;
  return upd;
}

void ImeEngine::RecordCandidateChoice(std::string_view rawKeys, std::string_view chosenUtf8) {
  if (rawKeys.empty() || chosenUtf8.empty()) {
    return;
  }
  learntChoices_[std::string(rawKeys)] = unicode::NormalizeNuktaFormsUtf8(chosenUtf8);
}

void ImeEngine::SetLearntChoices(std::unordered_map<std::string, std::string> choices) {
  for (auto &[rawKeys, chosen] : choices) {
    chosen = unicode::NormalizeNuktaFormsUtf8(chosen);
  }
  learntChoices_ = std::move(choices);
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
    std::string dictionaryValue;
    if (dict_.Lookup(it->first, dictionaryValue) &&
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
  if (input.empty()) {
    return "";
  }
  const bool useAc = withAutoCorrect && settings_.phoneticAutoCorrect;
  std::string converted;
  switch (settings_.currentLayout) {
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
    converted = FixedLayouts::ConvertNational(input, settings_.typingStyle);
    break;
  case LayoutId::Probhat:
    converted = FixedLayouts::ConvertProbhat(input, settings_.typingStyle);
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
  candidates.reserve(kMaxCandidates);

  // ConvertString output is already normalized; only learnt choices
  // (persisted by older builds in precomposed form) need the pass.
  const auto pushUnique = [&](const std::string &rawItem, bool alreadyNormalized = false) {
    const std::string item =
        alreadyNormalized ? rawItem : unicode::NormalizeNuktaFormsUtf8(rawItem);
    if (!item.empty() && candidates.size() < kMaxCandidates &&
        std::ranges::find(candidates, item) == candidates.end()) {
      candidates.push_back(item);
    }
  };

  // Ranking: learnt choice > exact rule conversion (auto-correct
  // primary, then direct phonetic) > dictionary prefix completions >
  // raw keys. The first entry is unchanged from the previous
  // three-candidate behavior, so commit-on-space is unaffected.
  if (const auto it = learntChoices_.find(rawKeys_); it != learntChoices_.end()) {
    pushUnique(it->second);
  }

  const std::string primary = ConvertString(rawKeys_, true);
  pushUnique(primary, true);

  if (IsPhoneticLayout(settings_.currentLayout)) {
    const std::string direct = ConvertString(rawKeys_, false);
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
    if (settings_.suggestionCandidates && plainSuggestionInput && HasSuggestionData()) {
      std::string lowered = rawKeys_;
      for (char &c : lowered) {
        if (c >= 'A' && c <= 'Z') {
          c = static_cast<char>(c - 'A' + 'a');
        }
      }
      for (const Suggestion &suggestion : suggestion_->Correct(lowered, kMaxCandidates)) {
        if (candidates.size() + 1 >= kMaxCandidates) {
          break;
        }
        pushUnique(suggestion.text);
      }
      const std::vector<Suggestion> wfstSuggestions =
          WfstReady() ? wfst_.Decode(lowered, kMaxCandidates) : std::vector<Suggestion>{};
      for (const Suggestion &suggestion : wfstSuggestions) {
        if (candidates.size() + 1 >= kMaxCandidates) {
          break;
        }
        pushUnique(suggestion.text);
      }
      for (const Suggestion &suggestion : suggestion_->Complete(lowered, kMaxCandidates)) {
        if (candidates.size() + 1 >= kMaxCandidates) {
          break;
        }
        pushUnique(suggestion.text);
      }
    }

    const bool plainWordPrefix =
        rawKeys_.size() >= 2 && std::ranges::all_of(rawKeys_, [](unsigned char c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        });
    if (settings_.phoneticAutoCorrect && plainWordPrefix &&
        candidates.size() + 1 < kMaxCandidates) {
      // Ask for more keys than there are slots: some convert to a
      // candidate already listed and are dropped as duplicates.
      constexpr size_t kPrefixKeysToConsider = 16;
      for (const std::string &key : dict_.FindKeysWithPrefix(rawKeys_, kPrefixKeysToConsider)) {
        if (candidates.size() + 1 >= kMaxCandidates) {
          break;
        }
        const bool plainKey = std::ranges::all_of(key, [](unsigned char c) {
          return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        });
        if (plainKey) {
          pushUnique(ConvertString(key, true), true);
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
    upd.composedUtf8 = cands.empty() ? ConvertString(rawKeys_, true) : cands.front();
    upd.candidatesUtf8 = cands;
  }
  return upd;
}

} // namespace suborno::engine
