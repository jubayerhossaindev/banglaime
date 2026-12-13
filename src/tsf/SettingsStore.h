// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../engine/Types.h"
#include <string>
#include <unordered_map>

namespace suborno::tsf {

class SettingsStore {
 public:
  static suborno::engine::SettingsState Load();
  static bool Save(const suborno::engine::SettingsState& state);
  static bool SaveMerged(
      const suborno::engine::SettingsState& baseline,
      const suborno::engine::SettingsState& requested,
      suborno::engine::SettingsState& savedState);
  static bool UpdateLayoutAndStyle(
      suborno::engine::LayoutId layout,
      suborno::engine::TypingStyle style,
      suborno::engine::SettingsState& previousState,
      suborno::engine::SettingsState& updatedState);
  static bool RollbackLayoutAndStyle(
      const suborno::engine::SettingsState& previousState,
      suborno::engine::LayoutId expectedLayout,
      suborno::engine::TypingStyle expectedStyle,
      bool expectedImeEnabled);
  static void NotifySettingsChanged();

  // Learnt words & candidate choice persistence under %APPDATA%\Suborno
  static std::unordered_map<std::string, std::string> LoadLearntChoices();
  static void SaveLearntChoice(const std::string& rawKeysUtf8, const std::string& chosenUtf8);
  static void ClearLearntWords();
  static void ClearCandidateChoices();
};

}  // namespace suborno::tsf
