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

#include <string>
#include <string_view>

#include "../tsf/Theme.h"

namespace suborno::app::draw {

std::wstring Utf8ToWide(std::string_view utf8);
std::string WideToUtf8(std::wstring_view wide);

inline int DpiScale(int px, UINT dpi) noexcept {
  return MulDiv(px, static_cast<int>(dpi ? dpi : 96), 96);
}

inline HFONT CreateUiFont(UINT dpi, int ptSize, int weight = FW_NORMAL,
                          const wchar_t* face = L"Segoe UI") {
  const int lfHeight = -MulDiv(ptSize, static_cast<int>(dpi ? dpi : 96), 72);
  return CreateFontW(lfHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

class BufferedPaint {
 public:
  BufferedPaint(HWND hwnd, HDC targetDc, const RECT& rc);
  ~BufferedPaint();
  HDC Dc() const noexcept { return memDc_ ? memDc_ : targetDc_; }

  BufferedPaint(const BufferedPaint&) = delete;
  BufferedPaint& operator=(const BufferedPaint&) = delete;

 private:
  HWND hwnd_ = nullptr;
  HDC targetDc_ = nullptr;
  HDC memDc_ = nullptr;
  HBITMAP bmp_ = nullptr;
  HBITMAP oldBmp_ = nullptr;
  RECT rc_{};
};

void ApplyRoundedWindowRegion(HWND hwnd, int radiusPx);
void ClampRectToMonitorWorkArea(RECT& rc);

void FillRoundRect(HDC hdc, const RECT& rc, int radiusPx, COLORREF fillCol,
                   COLORREF borderCol, int borderWidth = 1);
void DrawShieldBornoBadge(HDC hdc, const RECT& rc, COLORREF badgeCol, bool activeState);
void DrawWrenchIcon(HDC hdc, const RECT& rc, COLORREF col);
void DrawCrossIcon(HDC hdc, const RECT& rc, COLORREF col);
void DrawMinusIcon(HDC hdc, const RECT& rc, COLORREF col);
void DrawPlusIcon(HDC hdc, const RECT& rc, COLORREF col);
void DrawChevronDown(HDC hdc, const RECT& rc, COLORREF col);
void DrawChevronRight(HDC hdc, const RECT& rc, COLORREF col);
void DrawCheckmark(HDC hdc, const RECT& rc, COLORREF col);
void DrawCheckBox(HDC hdc, const RECT& boxRc, bool checked, bool hovered,
                  const suborno::tsf::ThemePalette& pal);
void DrawDropdown(HDC hdc, const RECT& rc, const wchar_t* text, bool hovered, bool open,
                  HFONT font, UINT dpi, const suborno::tsf::ThemePalette& pal);
void DrawSlider(HDC hdc, const RECT& trackRc, int minVal, int maxVal, int val,
                bool hovered, bool dragging, UINT dpi,
                const suborno::tsf::ThemePalette& pal);

}  // namespace suborno::app::draw
