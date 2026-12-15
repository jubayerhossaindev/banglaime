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

#include <vector>

namespace suborno::app {

class SettingsWindow {
public:
  SettingsWindow(HINSTANCE hInst, IAppController *controller);
  ~SettingsWindow();

  void Show(HWND parent);
  void Destroy();
  void RefreshTheme(suborno::engine::ThemeId theme);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }

private:
  enum class Tab { General = 0, Interface = 1, Topbar = 2, Input = 3 };

  struct ClickZone {
    RECT rc{};
    int id = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void OnDpiChanged(UINT newDpi);
  void RebuildFonts();
  void BuildHitZones();
  void OnLButtonDown(POINT pt);
  void OnMouseMove(POINT pt);
  void OnLButtonUp(POINT pt);
  void UpdateSliderFromPoint(int zoneId, POINT pt);
  void OpenDropdown(int dropdownId, const RECT &boxRc);

  HINSTANCE hInst_ = nullptr;
  IAppController *controller_ = nullptr;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 660;
  int height_ = 510;

  HFONT fontUi_ = nullptr;
  HFONT fontTitle_ = nullptr;
  HFONT fontSmall_ = nullptr;

  Tab activeTab_ = Tab::General;
  suborno::engine::SettingsState draft_;
  bool draftAutoStart_ = false;
  int hoverZoneId_ = 0;
  int openDropdownId_ = 0;
  int draggingSliderId_ = 0;
  bool draggingWindow_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};

  std::vector<ClickZone> zones_;
};

} // namespace suborno::app
