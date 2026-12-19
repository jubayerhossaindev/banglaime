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
#include "AppController.h"

namespace suborno::app {

class TopbarWindow {
public:
  TopbarWindow(HINSTANCE hInst, IAppController *controller);
  ~TopbarWindow();

  bool Create();
  void Destroy();
  void Show(bool visible);
  bool IsVisible() const noexcept;
  void UpdateFromSettings(const suborno::engine::SettingsState &st);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }

private:
  enum class Zone { None = -1, Shield = 0, Layout = 1, Wrench = 2, Close = 3 };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void OnTimer(UINT_PTR id);
  void OnDpiChanged(UINT newDpi);
  void RecalcLayout();
  Zone HitTest(POINT pt) const noexcept;
  void HandleZoneClick(Zone z);
  void SetOpacityPercent(int pct);
  void ResetIdleTimer();

  HINSTANCE hInst_ = nullptr;
  IAppController *controller_ = nullptr;
  HWND hwnd_ = nullptr;
  HFONT font_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 216;
  int height_ = 38;

  RECT zoneRects_[4]{};
  Zone hoverZone_ = Zone::None;
  Zone downZone_ = Zone::None;
  bool dragging_ = false;
  bool movedDuringDrag_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};
  bool menuOpen_ = false;
  ULONGLONG lastActivityTick_ = 0;
  int currentOpacityPct_ = -1; // Force initial SetLayeredWindowAttributes application.

  suborno::engine::SettingsState settings_;
};

} // namespace suborno::app
