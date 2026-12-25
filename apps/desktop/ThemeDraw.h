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
    if (FAILED(StringCchCopyW(lf.lfFaceName, ARRAYSIZE(lf.lfFaceName), L"Noto Sans Bengali"))) {
      return L"Nirmala UI";
    }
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

// Work area (monitor minus taskbar/appbars) of the monitor nearest to
// rc. Falls back to the primary work area, then the primary screen, so
// the result is never empty on a live desktop. Unlike
// SPI_GETWORKAREA this follows rc onto secondary monitors, including
// monitors at negative coordinates.
RECT MonitorWorkAreaForRect(const RECT &rc);

// Shrink rc to at most the work-area size, then move it fully inside
// the work area. Size is preserved whenever it already fits.
void FitRectToWorkArea(RECT &rc, const RECT &workArea);
void FitRectToMonitorWorkArea(RECT &rc);

// Position-only variant: size is preserved even when larger than the
// work area (anchored to its top-left then). For drag/menu placement
// where shrinking would clip content the caller sized deliberately.
void ClampRectToMonitorWorkArea(RECT &rc);

// True when at least 99% of rc lies inside the monitor work areas
// (union across monitors, so a valid multi-monitor straddle counts
// as visible but mirrored/overlapping work areas never double-count
// the same pixels). Display-change recovery uses this to tell a window
// the user deliberately placed across monitors -- leave it exactly
// there -- from one a monitor unplug/resolution shrink left lost or
// clipped, which must be pulled back into a work area. An empty or
// degenerate rect is not visible.
bool RectMostlyVisibleOnWorkAreas(const RECT &rc);

// Largest DPI, not exceeding dpi, at which a logicalW x logicalH
// window (96-DPI units) fits the work area. Fixed-layout windows use
// this so the whole layout scales down instead of the window being
// clipped by the screen edge on small/high-DPI displays. Floored at
// 48 so degenerate work areas still yield a usable layout; the rect
// fit above is the final guard there.
UINT FitDpiForLogicalSize(UINT dpi, int logicalW, int logicalH, const RECT &workArea);

// Window rect for WM_DPICHANGED: the system-supplied suggested rect
// (lParam) gives the position on the new monitor, width/height give
// our own size recomputed at the new DPI (the suggested size merely
// rescales the old rect, which is wrong after a work-area cap), and
// the result is fitted into that monitor's work area. A null/invalid
// suggested rect falls back to the window's current position.
RECT DpiChangedWindowRect(HWND hwnd, const RECT *suggested, int width, int height);

void FillRoundRect(HDC hdc, const RECT &rc, int radiusPx, COLORREF fillCol, COLORREF borderCol,
                   int borderWidth = 1);
// Suborno logo: red left half / green right half circle with a white
// dental স centred. Small rects (height <= 28) use a solid green
// circle so the split does not turn to mush at Top Bar size. The
// palette overload takes the theme's brandRed/brandGreen tokens; the
// plain overload uses the fixed brand colours. Inactive (English
// mode) mutes both halves toward grey.
void DrawSubornoLogo(HDC hdc, const RECT &rc, bool active, const suborno::tsf::ThemePalette &pal);
void DrawSubornoLogo(HDC hdc, const RECT &rc, bool active);
// Settings gear, stroke-drawn like DrawCrossIcon.
void DrawGearIcon(HDC hdc, const RECT &rc, COLORREF col);
// Legacy names kept for call-site stability: the badge now draws the
// Suborno logo and the wrench now draws the gear.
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
