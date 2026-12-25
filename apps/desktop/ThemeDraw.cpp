// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ThemeDraw.h"
#include "../../src/core/unicode/Unicode.h"

#include <algorithm>
#include <array>
#include <commctrl.h>

namespace suborno::app::draw {

std::wstring Utf8ToWide(std::string_view utf8) {
  const std::u16string u16 = suborno::engine::unicode::Utf8ToUtf16(utf8);
  return std::wstring(reinterpret_cast<const wchar_t *>(u16.data()), u16.size());
}

std::string WideToUtf8(std::wstring_view wide) {
  const std::u16string_view u16(reinterpret_cast<const char16_t *>(wide.data()), wide.size());
  return suborno::engine::unicode::Utf16ToUtf8(u16);
}

BufferedPaint::BufferedPaint(HWND, HDC targetDc, const RECT &rc) : targetDc_(targetDc), rc_(rc) {
  const int w = std::max(1L, rc.right - rc.left);
  const int h = std::max(1L, rc.bottom - rc.top);
  memDc_ = CreateCompatibleDC(targetDc);
  bmp_ = memDc_ ? CreateCompatibleBitmap(targetDc, w, h) : nullptr;
  if (!memDc_ || !bmp_) {
    // GDI allocation failure must not blank the window (the old code
    // selected a null bitmap and blitted undefined pixels). Fall back
    // to painting directly on the target DC: some flicker, never a
    // white/empty surface.
    if (bmp_) {
      DeleteObject(bmp_);
      bmp_ = nullptr;
    }
    if (memDc_) {
      DeleteDC(memDc_);
    }
    memDc_ = targetDc;
    return;
  }
  oldBmp_ = static_cast<HBITMAP>(SelectObject(memDc_, bmp_));
}

BufferedPaint::~BufferedPaint() {
  if (!bmp_) {
    return; // Direct-paint fallback: nothing to blit or release.
  }
  const int w = std::max(1L, rc_.right - rc_.left);
  const int h = std::max(1L, rc_.bottom - rc_.top);
  BitBlt(targetDc_, rc_.left, rc_.top, w, h, memDc_, 0, 0, SRCCOPY);
  SelectObject(memDc_, oldBmp_);
  DeleteObject(bmp_);
  DeleteDC(memDc_);
}

void ApplyRoundedWindowRegion(HWND hwnd, int radiusPx) {
  if (!hwnd)
    return;
  RECT rc{};
  GetWindowRect(hwnd, &rc);
  const int w = rc.right - rc.left;
  const int h = rc.bottom - rc.top;
  if (w <= 0 || h <= 0)
    return;
  HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, radiusPx, radiusPx);
  SetWindowRgn(hwnd, rgn, TRUE);
}

void ClampRectToMonitorWorkArea(RECT &rc) {
  HMONITOR hMon = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  RECT wa{.left = 0,
          .top = 0,
          .right = GetSystemMetrics(SM_CXSCREEN),
          .bottom = GetSystemMetrics(SM_CYSCREEN)};
  if (hMon && GetMonitorInfoW(hMon, &mi)) {
    wa = mi.rcWork;
  }
  const int w = rc.right - rc.left;
  const int h = rc.bottom - rc.top;
  if (rc.right > wa.right) {
    rc.left = wa.right - w;
    rc.right = wa.right;
  }
  if (rc.bottom > wa.bottom) {
    rc.top = wa.bottom - h;
    rc.bottom = wa.bottom;
  }
  if (rc.left < wa.left) {
    rc.left = wa.left;
    rc.right = wa.left + w;
  }
  if (rc.top < wa.top) {
    rc.top = wa.top;
    rc.bottom = wa.top + h;
  }
}

void FillRoundRect(HDC hdc, const RECT &rc, int radiusPx, COLORREF fillCol, COLORREF borderCol,
                   int borderWidth) {
  HBRUSH br = CreateSolidBrush(fillCol);
  HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, br));
  HPEN pen = (borderWidth > 0) ? CreatePen(PS_SOLID, borderWidth, borderCol)
                               : static_cast<HPEN>(GetStockObject(NULL_PEN));
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radiusPx, radiusPx);
  SelectObject(hdc, oldBr);
  SelectObject(hdc, oldPen);
  DeleteObject(br);
  if (borderWidth > 0)
    DeleteObject(pen);
}

void DrawShieldBornoBadge(HDC hdc, const RECT &rc, COLORREF badgeCol, bool activeState) {
  const int w = rc.right - rc.left;
  const int h = rc.bottom - rc.top;
  const int s = std::min(w, h);
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int halfW = std::max(6, (s * 42) / 100);
  const int halfH = std::max(7, (s * 48) / 100);

  const COLORREF fill = activeState ? badgeCol : RGB(78, 128, 224);
  HBRUSH br = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, fill);
  HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, br));
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));

  // Crisp shield polygon matching Borno/Suborno shield icon
  std::array<POINT, 7> pts{{
      {.x = cx - halfW + 2, .y = cy - halfH},
      {.x = cx + halfW - 2, .y = cy - halfH},
      {.x = cx + halfW, .y = cy - halfH + 3},
      {.x = cx + halfW, .y = cy + (halfH * 2) / 5},
      {.x = cx, .y = cy + halfH},
      {.x = cx - halfW, .y = cy + (halfH * 2) / 5},
      {.x = cx - halfW, .y = cy - halfH + 3},
  }};
  Polygon(hdc, pts.data(), static_cast<int>(pts.size()));

  SelectObject(hdc, oldBr);
  SelectObject(hdc, oldPen);
  DeleteObject(br);
  DeleteObject(pen);

  // Draw 'ব' inside when badge is large enough; subtle inner dot/glyph when tiny
  if (s >= 18) {
    const int fontPx = std::max(10, (s * 62) / 100);
    HFONT f = CreateFontW(-fontPx, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, BanglaUiFace());
    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, f));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT textRc{
        .left = cx - halfW, .top = cy - halfH, .right = cx + halfW, .bottom = cy + halfH - 1};
    DrawTextW(hdc, L"\u09AC", 1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
    DeleteObject(f);
  }
}

void DrawWrenchIcon(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int s = std::min(rc.right - rc.left, rc.bottom - rc.top);
  const int r = std::max(5, (s * 34) / 100);

  HPEN handlePen = CreatePen(PS_SOLID, std::max(2, r / 2), col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, handlePen));
  MoveToEx(hdc, cx - r + 2, cy - r + 2, nullptr);
  LineTo(hdc, cx + r - 1, cy + r - 1);
  SelectObject(hdc, oldPen);
  DeleteObject(handlePen);

  // Wrench head circle notch at top-left
  HBRUSH br = CreateSolidBrush(col);
  HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, br));
  HPEN nullPen = static_cast<HPEN>(GetStockObject(NULL_PEN));
  HPEN op = static_cast<HPEN>(SelectObject(hdc, nullPen));
  const int hr = std::max(3, r / 2 + 1);
  Ellipse(hdc, cx - r - 1, cy - r - 1, cx - r + hr * 2, cy - r + hr * 2);
  SelectObject(hdc, oldBr);
  SelectObject(hdc, op);
  DeleteObject(br);
}

void DrawCrossIcon(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int r = std::max(4, static_cast<int>(std::min(rc.right - rc.left, rc.bottom - rc.top) / 4));
  HPEN pen = CreatePen(PS_SOLID, 1, col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - r, cy - r, nullptr);
  LineTo(hdc, cx + r + 1, cy + r + 1);
  MoveToEx(hdc, cx + r, cy - r, nullptr);
  LineTo(hdc, cx - r - 1, cy + r + 1);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawMinusIcon(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int r = std::max(4, static_cast<int>(std::min(rc.right - rc.left, rc.bottom - rc.top) / 4));
  HPEN pen = CreatePen(PS_SOLID, 1, col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - r, cy, nullptr);
  LineTo(hdc, cx + r + 1, cy);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawPlusIcon(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int r = std::max(4, static_cast<int>(std::min(rc.right - rc.left, rc.bottom - rc.top) / 4));
  HPEN pen = CreatePen(PS_SOLID, 1, col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - r, cy, nullptr);
  LineTo(hdc, cx + r + 1, cy);
  MoveToEx(hdc, cx, cy - r, nullptr);
  LineTo(hdc, cx, cy + r + 1);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawChevronDown(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  HPEN pen = CreatePen(PS_SOLID, 1, col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - 4, cy - 2, nullptr);
  LineTo(hdc, cx, cy + 2);
  LineTo(hdc, cx + 5, cy - 3);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawChevronRight(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  HPEN pen = CreatePen(PS_SOLID, 1, col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - 2, cy - 4, nullptr);
  LineTo(hdc, cx + 2, cy);
  LineTo(hdc, cx - 3, cy + 5);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawCheckmark(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  HPEN pen = CreatePen(PS_SOLID, 2, col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - 4, cy, nullptr);
  LineTo(hdc, cx - 1, cy + 3);
  LineTo(hdc, cx + 5, cy - 4);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawCheckBox(HDC hdc, const RECT &boxRc, bool checked, bool hovered,
                  const suborno::tsf::ThemePalette &pal, bool pressed, bool disabled) {
  const COLORREF bg = disabled  ? pal.surfaceDisabled
                      : pressed ? pal.surfaceActive
                      : hovered ? pal.surfaceHover
                                : pal.checkBoxBg;
  const COLORREF bd = disabled  ? pal.subtleBorder
                      : checked ? pal.textSecondary
                                : pal.checkBoxBorder;
  FillRoundRect(hdc, boxRc, 4, bg, bd, 1);
  if (checked) {
    DrawCheckmark(hdc, boxRc, disabled ? pal.textDisabled : pal.checkTick);
  }
}

void DrawDropdown(HDC hdc, const RECT &rc, const wchar_t *text, bool hovered, bool open, HFONT font,
                  UINT dpi, const suborno::tsf::ThemePalette &pal, bool pressed, bool disabled) {
  const COLORREF bg = disabled            ? pal.surfaceDisabled
                      : pressed           ? pal.surfaceActive
                      : (hovered || open) ? pal.surfaceHover
                                          : pal.surfaceBg;
  const COLORREF bd = disabled ? pal.subtleBorder : open ? pal.textSecondary : pal.border;
  FillRoundRect(hdc, rc, DpiScale(6, dpi), bg, bd, 1);

  SetBkMode(hdc, TRANSPARENT);
  SetTextColor(hdc, disabled ? pal.textDisabled : pal.textPrimary);
  HFONT oldF = static_cast<HFONT>(SelectObject(hdc, font));
  RECT textRc{.left = rc.left + DpiScale(12, dpi),
              .top = rc.top,
              .right = rc.right - DpiScale(28, dpi),
              .bottom = rc.bottom};
  DrawTextW(hdc, text ? text : L"", -1, &textRc,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(hdc, oldF);

  RECT chevRc{.left = rc.right - DpiScale(24, dpi),
              .top = rc.top,
              .right = rc.right - DpiScale(6, dpi),
              .bottom = rc.bottom};
  DrawChevronDown(hdc, chevRc, disabled ? pal.textDisabled : pal.textPrimary);
}

void DrawSlider(HDC hdc, const RECT &trackRc, int minVal, int maxVal, int val, bool hovered,
                bool dragging, UINT dpi, const suborno::tsf::ThemePalette &pal, bool disabled) {
  const int cy = (trackRc.top + trackRc.bottom) / 2;
  const int trackH = DpiScale(4, dpi);
  RECT bar{.left = trackRc.left,
           .top = cy - trackH / 2,
           .right = trackRc.right,
           .bottom = cy + trackH / 2};
  const COLORREF trackCol = disabled ? pal.surfaceDisabled : pal.sliderTrack;
  FillRoundRect(hdc, bar, trackH, trackCol, trackCol, 0);

  const int span = std::max(1, maxVal - minVal);
  const int clamped = std::clamp(val, minVal, maxVal);
  const int usableW = std::max(1L, trackRc.right - trackRc.left);
  const int thumbX = trackRc.left + MulDiv(clamped - minVal, usableW, span);

  const int radius = DpiScale((!disabled && (hovered || dragging)) ? 8 : 7, dpi);
  HBRUSH br = CreateSolidBrush(disabled ? pal.textDisabled : pal.sliderThumb);
  HPEN pen = CreatePen(PS_SOLID, 1, disabled ? pal.subtleBorder : pal.border);
  HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, br));
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  Ellipse(hdc, thumbX - radius, cy - radius, thumbX + radius, cy + radius);
  SelectObject(hdc, oldBr);
  SelectObject(hdc, oldPen);
  DeleteObject(br);
  DeleteObject(pen);
}

HoverTooltip::~HoverTooltip() {
  Destroy();
}

void HoverTooltip::Destroy() {
  if (tip_) {
    DestroyWindow(tip_);
    tip_ = nullptr;
  }
  owner_ = nullptr;
  toolCount_ = 0;
}

void HoverTooltip::SetTools(HWND owner, HINSTANCE hInst, const RECT *rects,
                            const wchar_t *const *texts, size_t count) {
  if (!owner) {
    return;
  }
  if (!tip_ || owner_ != owner) {
    Destroy();
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                           WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
                           CW_USEDEFAULT, CW_USEDEFAULT, owner, nullptr, hInst, nullptr);
    if (!tip_) {
      return;
    }
    owner_ = owner;
    // Match the usual Windows hover delay instead of appearing instantly.
    SendMessageW(tip_, TTM_SETDELAYTIME, TTDT_INITIAL, 600);
    SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, 320);
  }
  for (size_t i = 0; i < toolCount_; ++i) {
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.hwnd = owner;
    ti.uId = static_cast<UINT_PTR>(i + 1);
    SendMessageW(tip_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
  }
  toolCount_ = 0;
  for (size_t i = 0; i < count; ++i) {
    if (!texts[i] || IsRectEmpty(&rects[i])) {
      continue;
    }
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_SUBCLASS;
    ti.hwnd = owner;
    ti.uId = static_cast<UINT_PTR>(toolCount_ + 1);
    ti.rect = rects[i];
    ti.lpszText = const_cast<wchar_t *>(texts[i]);
    if (SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti))) {
      ++toolCount_;
    }
  }
}

} // namespace suborno::app::draw
