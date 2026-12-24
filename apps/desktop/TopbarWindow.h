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
#include "ThemeDraw.h"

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
  void PaintNow();
  void OnTimer(UINT_PTR id);
  void OnDpiChanged(UINT newDpi, const RECT *suggested);
  void RecalcLayout();
  void RefreshTooltips();
  Zone HitTest(POINT pt) const noexcept;
  void HandleZoneClick(Zone z);
  // Keyboard focus model (BUG-008), following SettingsWindow: the four
  // zones form a Tab order with a visible focus ring and Enter/Space
  // activation. The window stays WS_EX_NOACTIVATE so mouse use never
  // steals focus from the typing application; keyboard focus enters
  // only through an explicit UIA SetFocus request, and Escape hands
  // focus back to the window that had it before.
  void SetFocusZone(Zone z, bool keyboard);
  void MoveFocus(int direction);
  bool OnKeyDown(WPARAM key);
  void RestorePreviousFocus();
  void SetOpacityPercent(int pct);
  void ResetIdleTimer();
  // Persist the current position when the user asked to remember it.
  // Shared by drag-end and drag-cancel: a cancel (capture stolen,
  // WM_CANCELMODE) leaves the bar at its already-applied,
  // work-area-clamped position, so persistence must match the visible
  // position instead of snapping back to the pre-drag spot on restart.
  void SaveDraggedPosition();
  // End a drag/pressed state whose button-up will never arrive,
  // saving the moved position first (see SaveDraggedPosition).
  void CancelDrag();

  HINSTANCE hInst_ = nullptr;
  IAppController *controller_ = nullptr;
  HWND hwnd_ = nullptr;
  HFONT font_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 216;
  int height_ = 38;

  RECT zoneRects_[4]{};
  Zone hoverZone_ = Zone::None;
  draw::HoverTooltip tooltip_;
  Zone downZone_ = Zone::None;
  Zone focusZone_ = Zone::Shield;
  bool focusRingVisible_ = false;
  HWND previousFocus_ = nullptr;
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
