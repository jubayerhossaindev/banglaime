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

class AboutWindow {
public:
  explicit AboutWindow(HINSTANCE hInst);
  ~AboutWindow();

  void Show(suborno::engine::ThemeId theme, bool openLicenseDirectly = false);
  void Destroy();
  void RefreshTheme(suborno::engine::ThemeId theme);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }

private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  static LRESULT CALLBACK ViewerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

  void OnPaint(HWND hwnd);
  void RebuildFonts();
  // Keyboard focus model (BUG-008), same pattern as Settings: the four
  // virtual buttons are in a Tab order with a visible focus ring and
  // Enter/Space activation.
  void Activate(int id);
  void SetFocusId(int id, bool keyboard);
  bool OnKeyDown(WPARAM key);
  void OpenTextViewer(const wchar_t *title, const std::wstring &body);
  std::wstring LoadLicenseFileText(bool openSourceNotice) const;

  HINSTANCE hInst_ = nullptr;
  HWND hwnd_ = nullptr;
  HWND hwndViewer_ = nullptr;
  HWND hwndViewerLabel_ = nullptr;
  HWND hwndViewerEdit_ = nullptr;
  HBRUSH viewerBgBrush_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 480;
  int height_ = 400;
  // The license viewer is a separate resizable window that can sit on a
  // different monitor than the About window, so it owns its DPI/font;
  // sharing dpi_/fontSmall_ let a viewer DPI change corrupt About's
  // size and fonts.
  UINT viewerDpi_ = 96;
  HFONT viewerFont_ = nullptr;

  HFONT fontTitle_ = nullptr;
  HFONT fontBig_ = nullptr;
  HFONT fontBody_ = nullptr;
  HFONT fontSmall_ = nullptr;

  suborno::engine::ThemeId theme_ = suborno::engine::ThemeId::Default;
  bool checkedUpdates_ = false;
  RECT rcClose_{};
  RECT rcCheckUpdate_{};
  RECT rcLicenseBtn_{};
  RECT rcOssBtn_{};
  int hoverId_ = 0; // 1 close, 2 check updates, 3 license, 4 oss
  int focusId_ = 2; // same ids; Check for Updates is first in Tab order
  bool focusRingVisible_ = false;
  bool dragging_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};
};

} // namespace suborno::app
