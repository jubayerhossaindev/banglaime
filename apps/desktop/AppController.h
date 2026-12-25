// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../../src/core/common/Types.h"
#include "../../src/core/common/UpdateInfo.h"

namespace suborno::app {

class IAppController {
public:
  virtual ~IAppController() = default;

  virtual bool ApplySettings(const suborno::engine::SettingsState &newState, bool updateAutoStart,
                             bool autoStartEnabled) = 0;
  virtual bool IsAutoStartEnabled() const = 0;

  virtual void ToggleImeEnabled() = 0;
  virtual void SetLayoutAndStyle(suborno::engine::LayoutId layout,
                                 suborno::engine::TypingStyle style) = 0;
  virtual void SetTheme(suborno::engine::ThemeId theme) = 0;
  virtual void ToggleShowCandidateWindow() = 0;
  virtual void ToggleNextWordPrediction() = 0;
  virtual void ClearLearntWords() = 0;
  virtual void ClearCandidateChoices() = 0;

  virtual void ShowWelcomeAgain() = 0;
  virtual void ShowSettings() = 0;
  virtual void ShowOsk() = 0;
  virtual void ShowLayoutEditor() = 0;
  virtual void ShowSyncType() = 0;
  virtual void ShowAbout() = 0;
  virtual void ShowLicenseViewer() = 0;
  virtual void OpenDocumentation() = 0;
  virtual void SwitchToTray() = 0;
  virtual void ExitApp() = 0;
  // Update notification (host-owned; no network in the TSF DLL).
  virtual suborno::engine::UpdateInfo GetUpdateInfo() const {
    return {};
  }
  virtual void SnoozeUpdate() {}
  virtual void StartUpdate() {}
};

} // namespace suborno::app
