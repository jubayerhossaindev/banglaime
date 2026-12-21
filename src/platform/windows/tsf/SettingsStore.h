// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../../../core/common/Types.h"
#include <string>
#include <unordered_map>

namespace suborno::tsf {

class SettingsStore {
public:
  static suborno::engine::SettingsState Load();
  static bool Save(const suborno::engine::SettingsState &state);
  static void NotifySettingsChanged();

  // Learnt words & candidate choice persistence under %APPDATA%\Suborno
  static std::unordered_map<std::string, std::string> LoadLearntChoices();
  static void SaveLearntChoice(const std::string &rawKeysUtf8, const std::string &chosenUtf8);
  static void RemoveLearntChoice(const std::string &rawKeysUtf8);
  static void ClearLearntWords();
  static void ClearCandidateChoices();
};

} // namespace suborno::tsf
