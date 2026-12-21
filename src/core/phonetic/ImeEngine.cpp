// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ImeEngine.h"
#include "Unicode.h"

#include <algorithm>

namespace suborno::engine {

ImeEngine::ImeEngine() = default;

bool ImeEngine::LoadAutoCorrectDictionary(const std::string &path) {
  return dict_.LoadFromFile(path);
}

bool ImeEngine::LoadKhiproSpec(const std::string &mimPath) {
  return khipro_.LoadFromFile(mimPath);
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
    auto it = std::find(settings_.enabledLayouts.begin(), settings_.enabledLayouts.end(),
                        settings_.currentLayout);
    if (it == settings_.enabledLayouts.end() || ++it == settings_.enabledLayouts.end()) {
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
      vec.erase(std::remove(vec.begin(), vec.end(), upd.committedUtf8), vec.end());
      vec.insert(vec.begin(), upd.committedUtf8);
      if (vec.size() > 5)
        vec.resize(5);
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
      vec.erase(std::remove(vec.begin(), vec.end(), upd.committedUtf8), vec.end());
      vec.insert(vec.begin(), upd.committedUtf8);
      if (vec.size() > 5)
        vec.resize(5);
    }
    lastCommittedWord_ = upd.committedUtf8;
  }
  rawKeys_.clear();
  upd.handled = true;
  upd.composing = false;
  return upd;
}

void ImeEngine::RecordCandidateChoice(std::string_view rawKeys, std::string_view chosenUtf8) {
  if (rawKeys.empty() || chosenUtf8.empty())
    return;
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
  if (input.empty())
    return "";
  const bool useAc = withAutoCorrect && settings_.phoneticAutoCorrect;
  std::string converted;
  switch (settings_.currentLayout) {
  case LayoutId::BornoPhonetic:
    converted = borno_.Convert(input, &dict_, useAc);
    break;
  case LayoutId::AvroPhonetic:
    converted = avro_.Convert(input, &dict_, useAc);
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
    converted = borno_.Convert(input, &dict_, useAc);
    break;
  }
  // Layout parsers keep upstream parity (precomposed য়/ড়/ঢ়); product output
  // is NFC for every layout. See unicode::NormalizeNuktaFormsUtf8.
  return unicode::NormalizeNuktaFormsUtf8(converted);
}

std::vector<std::string> ImeEngine::BuildCandidates() const {
  std::vector<std::string> candidates;
  if (rawKeys_.empty())
    return candidates;

  auto pushUnique = [&](const std::string &rawItem) {
    // Learnt choices persisted by older builds may hold precomposed forms.
    const std::string item = unicode::NormalizeNuktaFormsUtf8(rawItem);
    if (!item.empty() &&
        std::find(candidates.begin(), candidates.end(), item) == candidates.end()) {
      candidates.push_back(item);
    }
  };

  // Promote previously learnt user choice first if present
  if (const auto it = learntChoices_.find(rawKeys_); it != learntChoices_.end()) {
    pushUnique(it->second);
  }

  const std::string primary = ConvertString(rawKeys_, true);
  pushUnique(primary);

  if (IsPhoneticLayout(settings_.currentLayout)) {
    const std::string direct = ConvertString(rawKeys_, false);
    pushUnique(direct);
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
