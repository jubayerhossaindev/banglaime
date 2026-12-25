// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ThemeDraw.h"
#include "../../src/core/unicode/Unicode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <commctrl.h>
#include <utility>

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
  HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, radiusPx * 2, radiusPx * 2);
  SetWindowRgn(hwnd, rgn, TRUE);
}

RECT MonitorWorkAreaForRect(const RECT &rc) {
  HMONITOR hMon = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  if (hMon && GetMonitorInfoW(hMon, &mi) && mi.rcWork.right > mi.rcWork.left &&
      mi.rcWork.bottom > mi.rcWork.top) {
    return mi.rcWork;
  }
  RECT wa{.left = 0,
          .top = 0,
          .right = GetSystemMetrics(SM_CXSCREEN),
          .bottom = GetSystemMetrics(SM_CYSCREEN)};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  return wa;
}

void FitRectToWorkArea(RECT &rc, const RECT &workArea) {
  const int waW = workArea.right - workArea.left;
  const int waH = workArea.bottom - workArea.top;
  if (waW <= 0 || waH <= 0) {
    return;
  }
  const int w = std::clamp(static_cast<int>(rc.right - rc.left), 1, waW);
  const int h = std::clamp(static_cast<int>(rc.bottom - rc.top), 1, waH);
  rc.left = std::clamp(static_cast<int>(rc.left), static_cast<int>(workArea.left),
                       static_cast<int>(workArea.right) - w);
  rc.top = std::clamp(static_cast<int>(rc.top), static_cast<int>(workArea.top),
                      static_cast<int>(workArea.bottom) - h);
  rc.right = rc.left + w;
  rc.bottom = rc.top + h;
}

void FitRectToMonitorWorkArea(RECT &rc) {
  FitRectToWorkArea(rc, MonitorWorkAreaForRect(rc));
}

void ClampRectToMonitorWorkArea(RECT &rc) {
  const RECT wa = MonitorWorkAreaForRect(rc);
  const int waW = wa.right - wa.left;
  const int waH = wa.bottom - wa.top;
  if (waW <= 0 || waH <= 0) {
    return;
  }
  const int w = rc.right - rc.left;
  const int h = rc.bottom - rc.top;
  // Oversized rects anchor to the work-area origin; clamping the far
  // edge first and the near edge second (the old order) pushed them
  // back out past the far edge.
  rc.left = (w >= waW) ? wa.left
                       : std::clamp(static_cast<int>(rc.left), static_cast<int>(wa.left),
                                    static_cast<int>(wa.right) - w);
  rc.top = (h >= waH) ? wa.top
                      : std::clamp(static_cast<int>(rc.top), static_cast<int>(wa.top),
                                   static_cast<int>(wa.bottom) - h);
  rc.right = rc.left + w;
  rc.bottom = rc.top + h;
}

namespace {

// Intersections of `target` with each monitor work area, kept so the
// covered area can be measured as a union: mirrored or overlapping
// work areas must not count the same pixels twice (a window only 60%
// inside a mirrored pair would otherwise sum to 120% and look fully
// visible, so display-change recovery would never pull it back).
// Fixed capacity, no allocation on a display-change path; work areas
// beyond the cap are ignored, which can only under-count coverage and
// trigger the safe refit, never a false "visible".
constexpr size_t kMaxWorkAreaHits = 64;

struct WorkAreaCoverage {
  RECT target{};
  std::array<RECT, kMaxWorkAreaHits> hits{};
  size_t hitCount = 0;
};

BOOL CALLBACK CollectWorkAreaHits(HMONITOR hMon, HDC /*hdc*/, LPRECT /*rcMon*/, LPARAM lParam) {
  auto *coverage = reinterpret_cast<WorkAreaCoverage *>(lParam);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  if (GetMonitorInfoW(hMon, &mi) == FALSE) {
    return TRUE;
  }
  RECT hit{};
  if (IntersectRect(&hit, &coverage->target, &mi.rcWork) != FALSE &&
      coverage->hitCount < kMaxWorkAreaHits) {
    coverage->hits[coverage->hitCount++] = hit;
  }
  return TRUE;
}

// Exact union area of the hits by x-coordinate compression: between
// two adjacent distinct x edges the set of covering rects is
// constant, so merge the y-intervals of the rects spanning that slab.
long long WorkAreaUnionArea(const WorkAreaCoverage &coverage) {
  std::array<LONG, 2 * kMaxWorkAreaHits> xs{};
  size_t xCount = 0;
  for (size_t i = 0; i < coverage.hitCount; ++i) {
    xs[xCount++] = coverage.hits[i].left;
    xs[xCount++] = coverage.hits[i].right;
  }
  std::sort(xs.data(), xs.data() + xCount);
  const size_t uniqueXCount =
      static_cast<size_t>(std::unique(xs.data(), xs.data() + xCount) - xs.data());

  long long total = 0;
  std::array<std::pair<LONG, LONG>, kMaxWorkAreaHits> spans{};
  for (size_t slab = 0; slab + 1 < uniqueXCount; ++slab) {
    size_t spanCount = 0;
    for (size_t i = 0; i < coverage.hitCount; ++i) {
      const RECT &hit = coverage.hits[i];
      if (hit.left <= xs[slab] && hit.right >= xs[slab + 1]) {
        spans[spanCount++] = {hit.top, hit.bottom};
      }
    }
    std::sort(spans.data(), spans.data() + spanCount);
    long long coveredY = 0;
    LONG mergedTop = 0;
    LONG mergedBottom = 0;
    bool merging = false;
    for (size_t i = 0; i < spanCount; ++i) {
      if (!merging || spans[i].first > mergedBottom) {
        if (merging) {
          coveredY += static_cast<long long>(mergedBottom - mergedTop);
        }
        mergedTop = spans[i].first;
        mergedBottom = spans[i].second;
        merging = true;
      } else {
        mergedBottom = std::max(mergedBottom, spans[i].second);
      }
    }
    if (merging) {
      coveredY += static_cast<long long>(mergedBottom - mergedTop);
    }
    total += static_cast<long long>(xs[slab + 1] - xs[slab]) * coveredY;
  }
  return total;
}

} // namespace

bool RectMostlyVisibleOnWorkAreas(const RECT &rc) {
  const long long area =
      static_cast<long long>(rc.right - rc.left) * static_cast<long long>(rc.bottom - rc.top);
  if (area <= 0) {
    return false;
  }
  WorkAreaCoverage coverage{};
  coverage.target = rc;
  EnumDisplayMonitors(nullptr, nullptr, CollectWorkAreaHits, reinterpret_cast<LPARAM>(&coverage));
  // Fully (or near-fully, e.g. a taskbar-gap straddle) visible: the
  // user's position is valid, do not touch it. The union of hits is a
  // subset of rc, so it cannot exceed area; the clamp only guards
  // against arithmetic surprises.
  const long long covered = std::min(WorkAreaUnionArea(coverage), area);
  return covered * 100 >= area * 99;
}

UINT FitDpiForLogicalSize(UINT dpi, int logicalW, int logicalH, const RECT &workArea) {
  if (dpi == 0) {
    dpi = 96;
  }
  const int waW = workArea.right - workArea.left;
  const int waH = workArea.bottom - workArea.top;
  if (logicalW <= 0 || logicalH <= 0 || waW <= 0 || waH <= 0) {
    return dpi;
  }
  const int maxDpi = std::min(MulDiv(waW, 96, logicalW), MulDiv(waH, 96, logicalH));
  return std::min(dpi, static_cast<UINT>(std::max(48, maxDpi)));
}

RECT DpiChangedWindowRect(HWND hwnd, const RECT *suggested, int width, int height) {
  RECT anchor{};
  const bool haveSuggested = suggested != nullptr && suggested->right > suggested->left &&
                             suggested->bottom > suggested->top;
  if (haveSuggested) {
    anchor = *suggested;
  } else if (hwnd == nullptr || !GetWindowRect(hwnd, &anchor)) {
    anchor = RECT{.left = 0, .top = 0, .right = width, .bottom = height};
  }
  RECT rc{.left = anchor.left,
          .top = anchor.top,
          .right = anchor.left + std::max(1, width),
          .bottom = anchor.top + std::max(1, height)};
  // Fit against the suggested rect's monitor, not the resized rect's:
  // the system already chose that monitor for the DPI change.
  FitRectToWorkArea(rc, MonitorWorkAreaForRect(anchor));
  return rc;
}

void FillRoundRect(HDC hdc, const RECT &rc, int radiusPx, COLORREF fillCol, COLORREF borderCol,
                   int borderWidth) {
  HBRUSH br = CreateSolidBrush(fillCol);
  HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, br));
  HPEN pen = (borderWidth > 0) ? CreatePen(PS_SOLID, borderWidth, borderCol)
                               : static_cast<HPEN>(GetStockObject(NULL_PEN));
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radiusPx * 2, radiusPx * 2);
  SelectObject(hdc, oldBr);
  SelectObject(hdc, oldPen);
  DeleteObject(br);
  if (borderWidth > 0)
    DeleteObject(pen);
}

namespace {

// Blend a brand colour toward mid grey for the inactive (English
// mode) logo, keeping the red/green identity readable but muted.
COLORREF MuteBrandColor(COLORREF col) noexcept {
  const auto mix = [](BYTE channel) {
    return static_cast<BYTE>((static_cast<int>(channel) + 128) / 2);
  };
  return RGB(mix(GetRValue(col)), mix(GetGValue(col)), mix(GetBValue(col)));
}

} // namespace

void DrawSubornoLogo(HDC hdc, const RECT &rc, bool active, const suborno::tsf::ThemePalette &pal) {
  const int w = static_cast<int>(rc.right - rc.left);
  const int h = static_cast<int>(rc.bottom - rc.top);
  const int d = std::min(w, h);
  if (d <= 0) {
    return;
  }
  const int left = static_cast<int>(rc.left) + (w - d) / 2;
  const int top = static_cast<int>(rc.top) + (h - d) / 2;
  const RECT circle{.left = left, .top = top, .right = left + d, .bottom = top + d};

  COLORREF red = pal.brandRed;
  COLORREF green = pal.brandGreen;
  if (!active) {
    red = MuteBrandColor(red);
    green = MuteBrandColor(green);
  }

  // Small sizes: one solid green circle. Larger: red left half,
  // green right half, split by clipping the ellipse to each half so
  // the seam is exactly vertical.
  if (h <= 16) {
    HBRUSH br = CreateSolidBrush(green);
    HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, br));
    HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, GetStockObject(NULL_PEN)));
    Ellipse(hdc, circle.left, circle.top, circle.right, circle.bottom);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(br);
  } else {
    const int midX = (circle.left + circle.right) / 2;
    const RECT halves[2] = {
        {.left = circle.left, .top = circle.top, .right = midX, .bottom = circle.bottom},
        {.left = midX, .top = circle.top, .right = circle.right, .bottom = circle.bottom}};
    const COLORREF fills[2] = {red, green};
    for (int i = 0; i < 2; ++i) {
      HRGN ellipseRgn = CreateEllipticRgn(circle.left, circle.top, circle.right, circle.bottom);
      HRGN halfRgn =
          CreateRectRgn(halves[i].left, halves[i].top, halves[i].right, halves[i].bottom);
      HRGN clipRgn = CreateRectRgn(0, 0, 0, 0);
      if (ellipseRgn != nullptr && halfRgn != nullptr && clipRgn != nullptr &&
          CombineRgn(clipRgn, ellipseRgn, halfRgn, RGN_AND) != ERROR) {
        HBRUSH br = CreateSolidBrush(fills[i]);
        FillRgn(hdc, clipRgn, br);
        DeleteObject(br);
      }
      if (clipRgn != nullptr) {
        DeleteObject(clipRgn);
      }
      if (halfRgn != nullptr) {
        DeleteObject(halfRgn);
      }
      if (ellipseRgn != nullptr) {
        DeleteObject(ellipseRgn);
      }
    }
  }

  // White dental স centred. CreateUiFont resolves "Nirmala UI"
  // through the bundled Noto Sans Bengali chain; the point size is
  // chosen so the glyph height is roughly 60% of the circle.
  const int ptSize = std::max(7, (d * 45) / 100);
  HFONT font = CreateUiFont(96, ptSize, FW_BOLD, L"Nirmala UI");
  if (font == nullptr) {
    return;
  }
  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));
  const int oldBkMode = SetBkMode(hdc, TRANSPARENT);
  const COLORREF oldTextColor = SetTextColor(hdc, RGB(255, 255, 255));
  RECT textRc = circle;
  DrawTextW(hdc, L"\u09B8", 1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SetTextColor(hdc, oldTextColor);
  SetBkMode(hdc, oldBkMode);
  SelectObject(hdc, oldFont);
  DeleteObject(font);
}

void DrawSubornoLogo(HDC hdc, const RECT &rc, bool active) {
  // Fixed brand colours (the Light palette values) for callers that
  // have no palette at hand.
  suborno::tsf::ThemePalette pal{};
  pal.brandRed = RGB(198, 40, 40);
  pal.brandGreen = RGB(11, 122, 67);
  DrawSubornoLogo(hdc, rc, active, pal);
}

void DrawShieldBornoBadge(HDC hdc, const RECT &rc, COLORREF /*badgeCol*/, bool activeState) {
  DrawSubornoLogo(hdc, rc, activeState);
}

void DrawGearIcon(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int s = std::min(rc.right - rc.left, rc.bottom - rc.top);
  if (s <= 0) {
    return;
  }
  // Stroke-drawn like DrawCrossIcon: an outer ring, eight teeth and a
  // centre hole, all in one pen colour.
  const double outerR = std::max(4.0, s * 0.46);
  const double ringR = outerR * 0.72;
  const double holeR = std::max(1.5, outerR * 0.26);
  HPEN pen = CreatePen(PS_SOLID, std::max(1, s / 11), col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(NULL_BRUSH)));

  constexpr double kPi = 3.14159265358979323846;
  for (int i = 0; i < 8; ++i) {
    const double angle = -kPi / 2.0 + i * (kPi / 4.0);
    const double cosA = std::cos(angle);
    const double sinA = std::sin(angle);
    MoveToEx(hdc, cx + static_cast<int>(std::lround(ringR * cosA)),
             cy + static_cast<int>(std::lround(ringR * sinA)), nullptr);
    LineTo(hdc, cx + static_cast<int>(std::lround(outerR * cosA)),
           cy + static_cast<int>(std::lround(outerR * sinA)));
  }
  const int ring = static_cast<int>(std::lround(ringR));
  Ellipse(hdc, cx - ring, cy - ring, cx + ring + 1, cy + ring + 1);
  const int hole = static_cast<int>(std::lround(holeR));
  Ellipse(hdc, cx - hole, cy - hole, cx + hole + 1, cy + hole + 1);

  SelectObject(hdc, oldBr);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawWrenchIcon(HDC hdc, const RECT &rc, COLORREF col) {
  DrawGearIcon(hdc, rc, col);
}

void DrawCrossIcon(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int s = static_cast<int>(std::min(rc.right - rc.left, rc.bottom - rc.top));
  const int r = std::max(4, s / 4);
  HPEN pen = CreatePen(PS_SOLID, std::max(1, s / 11), col);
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
  const int s = static_cast<int>(std::min(rc.right - rc.left, rc.bottom - rc.top));
  const int u = std::max(1, s / 8);
  HPEN pen = CreatePen(PS_SOLID, std::max(1, s / 14), col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - u, cy - 2 * u, nullptr);
  LineTo(hdc, cx + u, cy);
  LineTo(hdc, cx - u, cy + 2 * u);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void DrawCheckmark(HDC hdc, const RECT &rc, COLORREF col) {
  const int cx = (rc.left + rc.right) / 2;
  const int cy = (rc.top + rc.bottom) / 2;
  const int s = static_cast<int>(std::min(rc.right - rc.left, rc.bottom - rc.top));
  const int u = std::max(1, s / 7);
  HPEN pen = CreatePen(PS_SOLID, std::max(2, s / 9), col);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  MoveToEx(hdc, cx - 2 * u, cy, nullptr);
  LineTo(hdc, cx - u / 2, cy + (3 * u) / 2);
  LineTo(hdc, cx + (5 * u) / 2, cy - 2 * u);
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
