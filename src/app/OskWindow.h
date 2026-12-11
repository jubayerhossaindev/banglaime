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

#include "../engine/ImeEngine.h"
#include "AppController.h"

#include <string>
#include <vector>

namespace suborno::app {

class OskWindow {
 public:
  OskWindow(HINSTANCE hInst, IAppController* controller);
  ~OskWindow();

  void Show(HWND inputTargetWindow = nullptr, HWND inputFocusWindow = nullptr);
  void Hide();
  void Destroy();
  void UpdateFromSettings(const suborno::engine::SettingsState& st);
  HWND Hwnd() const noexcept { return hwnd_; }

 private:
  struct KeyDef {
    WORD vk = 0;
    char lowerChar = 0;
    char upperChar = 0;
    const wchar_t* specialLabel = nullptr;
    int widthUnitsTimes100 = 100;  // 100 = 1.0u
    bool isModifier = false;
  };

  struct KeyBox {
    RECT rc{};
    int row = 0;
    int col = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void OnDpiChanged(UINT newDpi);
  static std::vector<std::vector<KeyDef>> BuildKeyRows();
  void RebuildLayout();
  void RebuildFonts();
  void SendVirtualKeyClick(const KeyDef& kd);
  void CaptureInputTargetFromForeground();
  bool RestoreInputTargetFocus();
  std::wstring ComputeKeyLegend(const KeyDef& kd) const;

  HINSTANCE hInst_ = nullptr;
  IAppController* controller_ = nullptr;
  HWND hwnd_ = nullptr;
  HWND inputTargetWindow_ = nullptr;
  HWND inputFocusWindow_ = nullptr;
  UINT dpi_ = 96;
  int scalePercent_ = 100;
  int width_ = 740;
  int height_ = 300;

  HFONT fontTitle_ = nullptr;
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
  int hoverButtonId_ = 0;  // -1 minus, -2 plus, -3 close, -4 eng, -5 bn, >= 100 keyBox index
  int pressedKeyBox_ = -1;
  bool dragging_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};
};

}  // namespace suborno::app
