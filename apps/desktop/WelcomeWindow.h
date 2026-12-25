// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>

#include "../../src/core/common/Types.h"

namespace suborno::app {

class IAppController;

// First-run welcome surface: reference hero (split red/green স logo,
// lilies and a faint keyboard, falling Bangla letters), two-colour
// slogan, layout selection, a real typing test box and
// Start / Later actions. Shown once; the host persists the seen marker
// through the finish callback. The Bangla/English shortcut itself is not
// advertised as text on this surface (product decision).
class WelcomeWindow {
public:
  WelcomeWindow(HINSTANCE hInst, IAppController *controller);
  ~WelcomeWindow();

  // onFinished runs exactly once per Show() when the user starts, defers
  // or closes the window; the host marks the welcome as seen there.
  void Show(suborno::engine::ThemeId theme, suborno::engine::LayoutId layout,
            suborno::engine::TypingStyle style, std::function<void()> onFinished);
  void Destroy();
  void RefreshTheme(suborno::engine::ThemeId theme);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }
  // Draws the typing box placeholder in an AA-contrast colour; called
  // from the edit subclass after the native control paints.
  void PaintEditPlaceholder(HWND edit);

private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void LayoutControls();
  void RebuildFonts();
  void OnPaint(HWND hwnd);
  void Activate(int id);
  void SelectLayout(int index, bool notifyController);
  void SetFocusId(int id, bool keyboard);
  bool OnKeyDown(WPARAM key);
  void Finish();

  HINSTANCE hInst_ = nullptr;
  IAppController *controller_ = nullptr;
  HWND hwnd_ = nullptr;
  HWND hwndEdit_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 660;
  int height_ = 560;

  HFONT fontTitle_ = nullptr;
  HFONT fontSubtitle_ = nullptr;
  HFONT fontSlogan_ = nullptr;
  HFONT fontBody_ = nullptr;
  HFONT fontSmall_ = nullptr;
  HFONT fontSun_ = nullptr;
  HFONT fontEdit_ = nullptr;

  suborno::engine::ThemeId theme_ = suborno::engine::ThemeId::Default;
  suborno::engine::LayoutId layout_ = suborno::engine::LayoutId::AvroPhonetic;
  suborno::engine::TypingStyle style_ = suborno::engine::TypingStyle::Normal;
  std::function<void()> onFinished_;
  bool finished_ = true;

  RECT rcClose_{};
  RECT rcPills_[4]{};
  RECT rcEdit_{};
  RECT rcStart_{};
  RECT rcLater_{};
  int hoverId_ = 0;
  int focusId_ = 30; // Start is the first Tab stop
  bool focusRingVisible_ = false;
  int animPhase_ = 0;
};

} // namespace suborno::app
