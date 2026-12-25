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

  // Applies the Windows language-indicator visibility choice. Hiding
  // saves the previous Windows state first (once) so turning the choice
  // off, or uninstalling, can restore exactly what was there before.
  // Save() calls this after persisting; it is also safe to call at
  // startup. Returns false only when the Windows state could not be
  // read or written.
  // force re-asserts the Windows state even when it already matches
  // (startup). Save() passes false so a layout switch does not pay a
  // SPIF_SENDCHANGE broadcast on every click.
  static bool ApplyLanguageIndicatorSetting(bool hide, bool force = false);

  // Atomic single-field write: persists only ImeEnabled + SettingsRevision
  // under HKCU\Software\Suborno, reading current values first so another
  // process's concurrent changes to other fields are never overwritten.
  // Returns false only when the registry write fails. Callers must update
  // in-memory state (SyncGlobalSettings) and broadcast
  // NotifySettingsChanged() themselves.
  static bool SetImeMode(bool enabled) noexcept;

  // Learnt words & candidate choice persistence under %APPDATA%\Suborno
  static std::unordered_map<std::string, std::string> LoadLearntChoices();
  static void SaveLearntChoice(const std::string &rawKeysUtf8, const std::string &chosenUtf8);
  static void RemoveLearntChoice(const std::string &rawKeysUtf8);
  static void ClearLearntWords();
  static void ClearCandidateChoices();
};

} // namespace suborno::tsf
