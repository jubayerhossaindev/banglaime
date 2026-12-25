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
#include <strsafe.h>

#include "Theme.h"

namespace suborno::app::draw {

std::wstring Utf8ToWide(std::string_view utf8);
std::string WideToUtf8(std::wstring_view wide);

inline int DpiScale(int px, UINT dpi) noexcept {
  return MulDiv(px, static_cast<int>(dpi ? dpi : 96), 96);
}

// Bangla UI font chain: our bundled Noto Sans Bengali (installed by the
// installer) first, then the Windows built-in Nirmala UI. Checked once.
inline const wchar_t *BanglaUiFace() {
  static const wchar_t *face = []() -> const wchar_t * {
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    StringCchCopyW(lf.lfFaceName, ARRAYSIZE(lf.lfFaceName), L"Noto Sans Bengali");
    bool found = false;
    HDC dc = GetDC(nullptr);
    if (dc != nullptr) {
      EnumFontFamiliesExW(
          dc, &lf,
          [](const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM param) -> int {
            *reinterpret_cast<bool *>(param) = true;
            return 0;
          },
          reinterpret_cast<LPARAM>(&found), 0);
      ReleaseDC(nullptr, dc);
    }
    return found ? L"Noto Sans Bengali" : L"Nirmala UI";
  }();
  return face;
}

inline HFONT CreateUiFont(UINT dpi, int ptSize, int weight = FW_NORMAL,
                          const wchar_t *face = L"Segoe UI") {
  const int lfHeight = -MulDiv(ptSize, static_cast<int>(dpi ? dpi : 96), 72);
  // A Nirmala UI request means "Bangla text": resolve through the chain.
  if (face != nullptr && lstrcmpW(face, L"Nirmala UI") == 0) {
    face = BanglaUiFace();
  }
  return CreateFontW(lfHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                     DEFAULT_PITCH | FF_DONTCARE, face);
}

class BufferedPaint {
public:
  BufferedPaint(HWND hwnd, HDC targetDc, const RECT &rc);
  ~BufferedPaint();
  HDC Dc() const noexcept {
    return memDc_;
  }

  BufferedPaint(const BufferedPaint &) = delete;
  BufferedPaint &operator=(const BufferedPaint &) = delete;

private:
  HDC targetDc_ = nullptr;
  HDC memDc_ = nullptr;
  HBITMAP bmp_ = nullptr;
  HBITMAP oldBmp_ = nullptr;
  RECT rc_{};
};

void ApplyRoundedWindowRegion(HWND hwnd, int radiusPx);
void ClampRectToMonitorWorkArea(RECT &rc);

void FillRoundRect(HDC hdc, const RECT &rc, int radiusPx, COLORREF fillCol, COLORREF borderCol,
                   int borderWidth = 1);
void DrawShieldBornoBadge(HDC hdc, const RECT &rc, COLORREF badgeCol, bool activeState);
void DrawWrenchIcon(HDC hdc, const RECT &rc, COLORREF col);
void DrawCrossIcon(HDC hdc, const RECT &rc, COLORREF col);
void DrawMinusIcon(HDC hdc, const RECT &rc, COLORREF col);
void DrawPlusIcon(HDC hdc, const RECT &rc, COLORREF col);
void DrawChevronDown(HDC hdc, const RECT &rc, COLORREF col);
void DrawChevronRight(HDC hdc, const RECT &rc, COLORREF col);
void DrawCheckmark(HDC hdc, const RECT &rc, COLORREF col);
// pressed uses surfaceActive (one step beyond hover); disabled uses
// the surfaceDisabled/textDisabled tokens and ignores hover/pressed.
void DrawCheckBox(HDC hdc, const RECT &boxRc, bool checked, bool hovered,
                  const suborno::tsf::ThemePalette &pal, bool pressed = false,
                  bool disabled = false);
void DrawDropdown(HDC hdc, const RECT &rc, const wchar_t *text, bool hovered, bool open, HFONT font,
                  UINT dpi, const suborno::tsf::ThemePalette &pal, bool pressed = false,
                  bool disabled = false);
void DrawSlider(HDC hdc, const RECT &trackRc, int minVal, int maxVal, int val, bool hovered,
                bool dragging, UINT dpi, const suborno::tsf::ThemePalette &pal,
                bool disabled = false);

// Native tooltip (TOOLTIPS_CLASS) for owner-drawn virtual controls.
// One instance per window; SetTools replaces the tool rectangles when
// layout, tab, or DPI changes. TTF_SUBCLASS lets the tooltip control
// track the mouse itself, so callers do not relay mouse messages.
// Texts must outlive the call (string literals are the intended use).
class HoverTooltip {
public:
  HoverTooltip() = default;
  ~HoverTooltip();
  HoverTooltip(const HoverTooltip &) = delete;
  HoverTooltip &operator=(const HoverTooltip &) = delete;

  void SetTools(HWND owner, HINSTANCE hInst, const RECT *rects, const wchar_t *const *texts,
                size_t count);
  void Destroy();

private:
  HWND tip_ = nullptr;
  HWND owner_ = nullptr;
  size_t toolCount_ = 0;
};

} // namespace suborno::app::draw
