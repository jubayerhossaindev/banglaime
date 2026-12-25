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

#include "../../src/core/phonetic/ImeEngine.h"
#include "AppController.h"

#include <string>
#include <vector>

namespace suborno::app {

class OskWindow {
public:
  OskWindow(HINSTANCE hInst, IAppController *controller);
  ~OskWindow();

  void Show();
  void Hide();
  void Destroy();
  void UpdateFromSettings(const suborno::engine::SettingsState &st);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }

private:
  struct KeyDef {
    WORD vk = 0;
    char lowerChar = 0;
    char upperChar = 0;
    const wchar_t *specialLabel = nullptr;
    int widthUnitsTimes100 = 100; // 100 = 1.0u
    bool isModifier = false;
  };

  struct KeyBox {
    RECT rc{};
    int row = 0;
    int col = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void OnDpiChanged(UINT newDpi, const RECT *suggested);
  // Rect at (x, y) fitted into workArea, first reducing the effective
  // scalePercent_ (never desiredScalePercent_) until the whole
  // keyboard fits, so no key column is clipped off-screen.
  RECT FittedRect(const RECT &workArea, int x, int y);
  static std::vector<std::vector<KeyDef>> BuildKeyRows();
  void RebuildLayout();
  void RebuildFonts();
  void SendVirtualKeyClick(const KeyDef &kd);
  std::wstring ComputeKeyLegend(const KeyDef &kd) const;
  // What the key types in Bangla mode, regardless of the current
  // mode: the red corner preview stays visible in English mode.
  std::wstring ComputeBanglaLegend(const KeyDef &kd) const;
  // Keyboard focus model (BUG-008), following SettingsWindow: header
  // buttons, mode pills, and every key form one Tab order (ids match
  // the accessibility element ids: 1..5 pill row, 100+i keys) with a
  // visible focus ring, arrow-key grid navigation, and Enter/Space
  // activation. The window stays WS_EX_NOACTIVATE so mouse use never
  // steals focus from the typing application; keyboard focus enters
  // only through an explicit UIA SetFocus request. Activating a
  // character key first hands focus back to the previous window so
  // the synthesized keystroke lands in the typing application, not
  // in this window.
  void SetFocusId(int id, bool keyboard);
  void MoveFocus(int direction);
  void MoveFocusGrid(int dx, int dy);
  bool ActivateId(int id, bool fromKeyboard);
  bool OnKeyDown(WPARAM key);
  void RestorePreviousFocus();
  RECT FocusRect(int id) const;

  HINSTANCE hInst_ = nullptr;
  IAppController *controller_ = nullptr;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;
  int scalePercent_ = 100;        // effective, work-area-capped
  int desiredScalePercent_ = 100; // user-chosen via +/- buttons
  int width_ = 740;
  int height_ = 300;

  HFONT fontKey_ = nullptr;
  HFONT fontBangla_ = nullptr;
  HFONT fontHint_ = nullptr;

  suborno::engine::SettingsState settings_;
  suborno::engine::ImeEngine previewEngine_;

  bool shiftSticky_ = false;
  bool capsActive_ = false;
  bool ctrlSticky_ = false;

  RECT rcBtnMinus_{};
  RECT rcBtnPlus_{};
  RECT rcBtnClose_{};
  RECT rcBtnEng_{};
  RECT rcBtnBangla_{};

  std::vector<std::vector<KeyDef>> rows_;
  std::vector<KeyBox> keyBoxes_;
  int hoverButtonId_ = 0; // -1 minus, -2 plus, -3 close, -4 eng, -5 bn, >= 100 keyBox index
  int pressedKeyBox_ = -1;
  int pressedButtonId_ = 0; // 1 minus, 2 plus, 3 close, 4 eng, 5 bangla
  int focusId_ = 100;       // accessibility id of the virtually focused control
  bool focusRingVisible_ = false;
  HWND previousFocus_ = nullptr;
  bool dragging_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};
};

} // namespace suborno::app
