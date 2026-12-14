// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from the Borno Lite global-input model (Copyright (C) Jayed Ahsan Saad).

#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>
#include <string>

#include "../engine/ImeEngine.h"

namespace suborno::app {

class KeyboardHook {
 public:
  using ImeStateChanged = std::function<void(bool)>;

  KeyboardHook() = default;
  ~KeyboardHook();

  bool Start(HINSTANCE instance,
             const suborno::engine::SettingsState& settings,
             const std::wstring& applicationDirectory,
             ImeStateChanged imeStateChanged,
             std::wstring& error);
  bool Stop() noexcept;
  void SetSettings(const suborno::engine::SettingsState& settings);

 private:
  static LRESULT CALLBACK HookProc(int code, WPARAM wParam, LPARAM lParam);
  LRESULT HandleKey(int code, WPARAM wParam, LPARAM lParam);
  void UpdateModifierState(UINT virtualKey, bool keyDown, bool extended);
  bool IsModifierDown() const noexcept;
  bool IsToggleShortcut(WPARAM key) const;
  wchar_t TranslateVirtualKey(UINT key, UINT scanCode) const;
  void ToggleIme();
  void CommitComposition();
  void ReplaceComposition(const std::string& textUtf8);
  bool SendCompositionInput(size_t backspaceCount,
                            const std::string& textUtf8) const;
  void ResetCompositionForFocusChange();

  static KeyboardHook* activeInstance_;
  static constexpr ULONG_PTR kInjectedInputTag = 0x5355424F524E4F31ULL;

  HINSTANCE instance_ = nullptr;
  HHOOK hook_ = nullptr;
  HKL keyboardLayout_ = nullptr;
  HWND compositionWindow_ = nullptr;
  DWORD processId_ = 0;
  bool controlDown_ = false;
  bool altDown_ = false;
  bool shiftDown_ = false;
  bool windowsKeyDown_ = false;
  ImeStateChanged imeStateChanged_;
  suborno::engine::SettingsState settings_;
  suborno::engine::ImeEngine engine_;
  std::string shownCompositionUtf8_;
};

}  // namespace suborno::app
