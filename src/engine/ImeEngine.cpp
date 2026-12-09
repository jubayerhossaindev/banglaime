// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ImeEngine.h"
#include "Unicode.h"

#include <algorithm>

namespace suborno::engine {

ImeEngine::ImeEngine() = default;

bool ImeEngine::LoadAutoCorrectDictionary(const std::string& path) {
  return dict_.LoadFromFile(path);
}

bool ImeEngine::LoadKhiproSpec(const std::string& mimPath) {
  return khipro_.LoadFromFile(mimPath);
}

void ImeEngine::SetSettings(const SettingsState& settings) {
  settings_ = settings;
  if (settings_.enabledLayouts.empty()) {
    settings_.enabledLayouts.push_back(LayoutId::BornoPhonetic);
  }
}

CompositionUpdate ImeEngine::ToggleImeEnabled() {
  CompositionUpdate upd;
  if (!rawKeys_.empty()) {
    upd.committedUtf8 = ConvertString(rawKeys_, true);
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
    upd.committedUtf8 = ConvertString(rawKeys_, true);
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
  rawKeys_.clear();
  upd.handled = true;
  upd.composing = false;
  return upd;
}

std::string ImeEngine::ConvertString(std::string_view input, bool withAutoCorrect) const {
  if (input.empty()) return "";
  const bool useAc = withAutoCorrect && settings_.phoneticAutoCorrect;
  switch (settings_.currentLayout) {
    case LayoutId::BornoPhonetic:
      return borno_.Convert(input, &dict_, useAc);
    case LayoutId::AvroPhonetic:
      return avro_.Convert(input, &dict_, useAc);
    case LayoutId::Khipro:
      return khipro_.Convert(input);
    case LayoutId::National:
      return FixedLayouts::ConvertNational(input, settings_.typingStyle);
    case LayoutId::Probhat:
      return FixedLayouts::ConvertProbhat(input, settings_.typingStyle);
    default:
      return borno_.Convert(input, &dict_, useAc);
  }
}

std::vector<std::string> ImeEngine::BuildCandidates() const {
  std::vector<std::string> candidates;
  if (rawKeys_.empty()) return candidates;

  const std::string primary = ConvertString(rawKeys_, true);
  if (!primary.empty()) {
    candidates.push_back(primary);
  }

  if (IsPhoneticLayout(settings_.currentLayout)) {
    const std::string direct = ConvertString(rawKeys_, false);
    if (!direct.empty() && direct != primary) {
      candidates.push_back(direct);
    }
    if (rawKeys_ != primary && rawKeys_ != direct) {
      candidates.push_back(rawKeys_);
    }
  }
  return candidates;
}

CompositionUpdate ImeEngine::BuildUpdate(bool handled) const {
  CompositionUpdate upd;
  upd.handled = handled;
  upd.composing = !rawKeys_.empty();
  upd.rawKeysUtf8 = rawKeys_;
  if (!rawKeys_.empty()) {
    upd.composedUtf8 = ConvertString(rawKeys_, true);
    upd.candidatesUtf8 = BuildCandidates();
  }
  return upd;
}

}  // namespace suborno::engine
