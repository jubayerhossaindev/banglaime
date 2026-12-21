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

#include "../../src/core/common/Types.h"

#include <string>

namespace suborno::app {

class SyncTypeWindow {
public:
  explicit SyncTypeWindow(HINSTANCE hInst);
  ~SyncTypeWindow();

  void Show(suborno::engine::ThemeId theme);
  void Destroy();
  void RefreshTheme(suborno::engine::ThemeId theme);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }

private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void RebuildFonts();
  void RefreshNetworkInfo();
  void CopyIpToClipboard();
  // Keyboard focus model (BUG-008), same pattern as Settings: the two
  // virtual buttons are in a Tab order with a visible focus ring and
  // Enter/Space activation.
  void Activate(int id);
  void SetFocusId(int id, bool keyboard);
  bool OnKeyDown(WPARAM key);

  HINSTANCE hInst_ = nullptr;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 360;
  int height_ = 410;

  HFONT fontTitle_ = nullptr;
  HFONT fontBody_ = nullptr;
  HFONT fontIp_ = nullptr;

  suborno::engine::ThemeId theme_ = suborno::engine::ThemeId::Default;
  std::wstring localIp_ = L"127.0.0.1";
  bool copiedFeedback_ = false;
  bool copyFailedFeedback_ = false;
  RECT rcClose_{};
  RECT rcCopyBtn_{};
  int hoverId_ = 0; // 1 close, 2 copy
  int pressedId_ = 0;
  int focusId_ = 2; // 1 close, 2 copy; Copy is the primary action
  bool focusRingVisible_ = false;
  bool dragging_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};
};

} // namespace suborno::app
