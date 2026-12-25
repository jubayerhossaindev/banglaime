// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "OskWindow.h"
#include "AccessibilityProvider.h"
#include "Theme.h"
#include "ThemeDraw.h"
#include "tsf/Globals.h"
#include "tsf/SettingsStore.h"

#include <algorithm>
#include <cctype>

namespace suborno::app {

namespace {

constexpr wchar_t kOskClassName[] = L"SubornoOnScreenKeyboard";

// Reference special-key icons, stroke-drawn like the ThemeDraw icons
// so no symbol font is needed: Backspace tag with an x, Tab arrow
// into a bar, Caps/Shift up arrow (Caps underlined), Enter return
// arrow. Ctrl and Space stay text-only, as in the reference.
bool HasSpecialKeyIcon(WORD vk) {
  return vk == VK_BACK || vk == VK_TAB || vk == VK_CAPITAL || vk == VK_LSHIFT || vk == VK_RSHIFT ||
         vk == VK_RETURN;
}

void DrawSpecialKeyIcon(HDC hdc, const RECT &rc, WORD vk, COLORREF col, int penWidth) {
  HPEN pen = CreatePen(PS_SOLID, penWidth, col);
  HGDIOBJ oldPen = SelectObject(hdc, pen);
  HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
  const int x0 = rc.left;
  const int x1 = rc.right;
  const int y0 = rc.top;
  const int y1 = rc.bottom;
  const int midY = (y0 + y1) / 2;
  const int w = x1 - x0;
  const int h = y1 - y0;
  auto line = [&](int ax, int ay, int bx, int by) {
    MoveToEx(hdc, ax, ay, nullptr);
    LineTo(hdc, bx, by);
  };
  if (vk == VK_BACK) {
    const POINT tag[] = {{x0, midY}, {x0 + w / 3, y0}, {x1, y0}, {x1, y1}, {x0 + w / 3, y1}};
    Polygon(hdc, tag, 5);
    const int cx = x0 + (2 * w) / 3;
    const int r = h / 4;
    line(cx - r, midY - r, cx + r, midY + r);
    line(cx - r, midY + r, cx + r, midY - r);
  } else if (vk == VK_TAB) {
    line(x0, midY, x1 - w / 4, midY);
    line(x1 - w / 2, y0 + h / 4, x1 - w / 4, midY);
    line(x1 - w / 2, y1 - h / 4, x1 - w / 4, midY);
    line(x1, y0, x1, y1);
  } else if (vk == VK_RETURN) {
    line(x1, y0, x1, midY);
    line(x1, midY, x0 + w / 4, midY);
    line(x0 + w / 2, midY - h / 4, x0 + w / 4, midY);
    line(x0 + w / 2, midY + h / 4, x0 + w / 4, midY);
  } else { // Caps / Shift up arrow
    const int cx = (x0 + x1) / 2;
    const int shaft = w / 5;
    const int arrowBottom = (vk == VK_CAPITAL) ? y1 - h / 4 : y1;
    const POINT arrow[] = {{cx, y0},
                           {x1, y0 + h / 2},
                           {cx + shaft, y0 + h / 2},
                           {cx + shaft, arrowBottom},
                           {cx - shaft, arrowBottom},
                           {cx - shaft, y0 + h / 2},
                           {x0, y0 + h / 2}};
    Polygon(hdc, arrow, 7);
    if (vk == VK_CAPITAL) {
      line(x0, y1, x1, y1);
    }
  }
  SelectObject(hdc, oldBrush);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

} // namespace

std::vector<std::vector<OskWindow::KeyDef>> OskWindow::BuildKeyRows() {
  return {
      {
          {.vk = VK_OEM_3,
           .lowerChar = '`',
           .upperChar = '~',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '1',
           .lowerChar = '1',
           .upperChar = '!',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '2',
           .lowerChar = '2',
           .upperChar = '@',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '3',
           .lowerChar = '3',
           .upperChar = '#',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '4',
           .lowerChar = '4',
           .upperChar = '$',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '5',
           .lowerChar = '5',
           .upperChar = '%',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '6',
           .lowerChar = '6',
           .upperChar = '^',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '7',
           .lowerChar = '7',
           .upperChar = '&',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '8',
           .lowerChar = '8',
           .upperChar = '*',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '9',
           .lowerChar = '9',
           .upperChar = '(',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = '0',
           .lowerChar = '0',
           .upperChar = ')',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_MINUS,
           .lowerChar = '-',
           .upperChar = '_',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_PLUS,
           .lowerChar = '=',
           .upperChar = '+',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_BACK,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Backspace",
           .widthUnitsTimes100 = 200,
           .isModifier = true},
      },
      {
          {.vk = VK_TAB,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Tab",
           .widthUnitsTimes100 = 150,
           .isModifier = true},
          {.vk = 'Q',
           .lowerChar = 'q',
           .upperChar = 'Q',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'W',
           .lowerChar = 'w',
           .upperChar = 'W',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'E',
           .lowerChar = 'e',
           .upperChar = 'E',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'R',
           .lowerChar = 'r',
           .upperChar = 'R',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'T',
           .lowerChar = 't',
           .upperChar = 'T',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'Y',
           .lowerChar = 'y',
           .upperChar = 'Y',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'U',
           .lowerChar = 'u',
           .upperChar = 'U',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'I',
           .lowerChar = 'i',
           .upperChar = 'I',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'O',
           .lowerChar = 'o',
           .upperChar = 'O',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'P',
           .lowerChar = 'p',
           .upperChar = 'P',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_4,
           .lowerChar = '[',
           .upperChar = '{',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_6,
           .lowerChar = ']',
           .upperChar = '}',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_5,
           .lowerChar = '\\',
           .upperChar = '|',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
      },
      {
          {.vk = VK_CAPITAL,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Caps",
           .widthUnitsTimes100 = 175,
           .isModifier = true},
          {.vk = 'A',
           .lowerChar = 'a',
           .upperChar = 'A',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'S',
           .lowerChar = 's',
           .upperChar = 'S',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'D',
           .lowerChar = 'd',
           .upperChar = 'D',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'F',
           .lowerChar = 'f',
           .upperChar = 'F',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'G',
           .lowerChar = 'g',
           .upperChar = 'G',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'H',
           .lowerChar = 'h',
           .upperChar = 'H',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'J',
           .lowerChar = 'j',
           .upperChar = 'J',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'K',
           .lowerChar = 'k',
           .upperChar = 'K',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'L',
           .lowerChar = 'l',
           .upperChar = 'L',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_1,
           .lowerChar = ';',
           .upperChar = ':',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_7,
           .lowerChar = '\'',
           .upperChar = '"',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_RETURN,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Enter",
           .widthUnitsTimes100 = 175,
           .isModifier = true},
      },
      {
          {.vk = VK_LSHIFT,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Shift",
           .widthUnitsTimes100 = 225,
           .isModifier = true},
          {.vk = 'Z',
           .lowerChar = 'z',
           .upperChar = 'Z',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'X',
           .lowerChar = 'x',
           .upperChar = 'X',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'C',
           .lowerChar = 'c',
           .upperChar = 'C',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'V',
           .lowerChar = 'v',
           .upperChar = 'V',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'B',
           .lowerChar = 'b',
           .upperChar = 'B',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'N',
           .lowerChar = 'n',
           .upperChar = 'N',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = 'M',
           .lowerChar = 'm',
           .upperChar = 'M',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_COMMA,
           .lowerChar = ',',
           .upperChar = '<',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_PERIOD,
           .lowerChar = '.',
           .upperChar = '>',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_OEM_2,
           .lowerChar = '/',
           .upperChar = '?',
           .specialLabel = nullptr,
           .widthUnitsTimes100 = 100,
           .isModifier = false},
          {.vk = VK_RSHIFT,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Shift",
           .widthUnitsTimes100 = 225,
           .isModifier = true},
      },
      {
          {.vk = VK_LCONTROL,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Ctrl",
           .widthUnitsTimes100 = 150,
           .isModifier = true},
          {.vk = VK_SPACE,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Space",
           .widthUnitsTimes100 = 1150,
           .isModifier = true},
          {.vk = VK_RCONTROL,
           .lowerChar = 0,
           .upperChar = 0,
           .specialLabel = L"Ctrl",
           .widthUnitsTimes100 = 150,
           .isModifier = true},
      },
  };
}

OskWindow::OskWindow(HINSTANCE hInst, IAppController *controller)
    : hInst_(hInst), controller_(controller), rows_(BuildKeyRows()) {}

OskWindow::~OskWindow() {
  Destroy();
}

void OskWindow::RebuildFonts() {
  if (fontKey_)
    DeleteObject(fontKey_);
  if (fontBangla_)
    DeleteObject(fontBangla_);
  if (fontHint_)
    DeleteObject(fontHint_);
  const UINT effDpi = static_cast<UINT>(MulDiv(static_cast<int>(dpi_), scalePercent_, 100));
  fontKey_ = draw::CreateUiFont(effDpi, 12, FW_NORMAL, L"Segoe UI");
  fontBangla_ = draw::CreateUiFont(effDpi, 12, FW_NORMAL, L"Nirmala UI");
  fontHint_ = draw::CreateUiFont(effDpi, 9, FW_NORMAL, L"Nirmala UI");
}

void OskWindow::RebuildLayout() {
  auto s = [this](int px) { return MulDiv(draw::DpiScale(px, dpi_), scalePercent_, 100); };

  // Reference layout: no title bar. The top row inside the card is
  // the ENG/Bangla pills on the left and the size/close buttons on
  // the right; the empty part of that row is the drag handle.
  // audit_native_surfaces.ps1 mirrors these numbers for its clicks.
  const int marginX = s(14);
  const int topPad = s(12);
  const int btnSz = s(32);

  const int rowH = s(40);
  const int rowGap = s(5);
  const int keyGap = s(4);
  const int unitW = s(48);
  const int rowsTotalW = MulDiv(1450, unitW, 100) + keyGap * 13;

  width_ = marginX * 2 + rowsTotalW;
  const int pillY = topPad;
  const int pillW = s(108);
  const int pillH = s(32);
  const int rowsStartY = pillY + pillH + s(10);
  height_ = rowsStartY + 5 * rowH + 4 * rowGap + s(12);

  rcBtnClose_ = {.left = width_ - marginX - btnSz,
                 .top = pillY,
                 .right = width_ - marginX,
                 .bottom = pillY + pillH};
  rcBtnPlus_ = {.left = rcBtnClose_.left - s(4) - btnSz,
                .top = pillY,
                .right = rcBtnClose_.left - s(4),
                .bottom = pillY + pillH};
  rcBtnMinus_ = {.left = rcBtnPlus_.left - s(4) - btnSz,
                 .top = pillY,
                 .right = rcBtnPlus_.left - s(4),
                 .bottom = pillY + pillH};

  rcBtnEng_ = {.left = marginX, .top = pillY, .right = marginX + pillW, .bottom = pillY + pillH};
  rcBtnBangla_ = {.left = rcBtnEng_.right + s(6),
                  .top = pillY,
                  .right = rcBtnEng_.right + s(6) + pillW,
                  .bottom = pillY + pillH};

  keyBoxes_.clear();
  for (int r = 0; r < static_cast<int>(rows_.size()); ++r) {
    const auto &row = rows_[static_cast<size_t>(r)];
    const int y = rowsStartY + r * (rowH + rowGap);
    const int numGaps = static_cast<int>(row.size()) - 1;
    const int availW = rowsTotalW - numGaps * keyGap;
    int rowUnits = 0;
    for (const auto &kd : row) {
      rowUnits += kd.widthUnitsTimes100;
    }
    int x = marginX;
    for (int c = 0; c < static_cast<int>(row.size()); ++c) {
      const int w = (c + 1 == static_cast<int>(row.size()))
                        ? (marginX + rowsTotalW - x)
                        : MulDiv(availW, row[static_cast<size_t>(c)].widthUnitsTimes100, rowUnits);
      keyBoxes_.push_back(
          {.rc = {.left = x, .top = y, .right = x + w, .bottom = y + rowH}, .row = r, .col = c});
      x += w + keyGap;
    }
  }
}

RECT OskWindow::FittedRect(const RECT &workArea, int x, int y) {
  const int waW = workArea.right - workArea.left;
  const int waH = workArea.bottom - workArea.top;
  // Start from the user-chosen scale every time so moving back to a
  // larger monitor restores it; only the effective scale is capped.
  if (scalePercent_ != desiredScalePercent_) {
    scalePercent_ = desiredScalePercent_;
    RebuildFonts();
    RebuildLayout();
  }
  // Title/buttons scale with DPI only, keys with DPI x scale, so the
  // size is not exactly proportional to scalePercent_; iterate (each
  // step strictly lowers the scale, floored at 40%) until it fits.
  while (waW > 0 && waH > 0 && (width_ > waW || height_ > waH) && scalePercent_ > 40) {
    int next = scalePercent_ - 1;
    if (width_ > waW) {
      next = std::min(next, MulDiv(scalePercent_, waW, width_));
    }
    if (height_ > waH) {
      next = std::min(next, MulDiv(scalePercent_, waH, height_));
    }
    scalePercent_ = std::max(40, next);
    RebuildFonts();
    RebuildLayout();
  }
  RECT rc{.left = x, .top = y, .right = x + width_, .bottom = y + height_};
  draw::FitRectToWorkArea(rc, workArea);
  width_ = rc.right - rc.left;
  height_ = rc.bottom - rc.top;
  return rc;
}

void OskWindow::Show() {
  settings_ = suborno::tsf::SettingsStore::Load();
  desiredScalePercent_ = settings_.oskSizePercent;
  const std::wstring dictPath =
      suborno::tsf::ResolveAssetPath(hInst_, L"dictionaries\\autocorrect.sbd");
  if (!dictPath.empty()) {
    previewEngine_.LoadAutoCorrectDictionary(draw::WideToUtf8(dictPath));
  }
  const std::wstring khiproPath = suborno::tsf::ResolveAssetPath(hInst_, L"layouts\\bn-khipro.mim");
  if (!khiproPath.empty()) {
    previewEngine_.LoadKhiproSpec(draw::WideToUtf8(khiproPath));
  }
  previewEngine_.SetSettings(settings_);

  if (!hwnd_) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = OskWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kOskClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kOskClassName,
                            L"Suborno On-Screen Keyboard", WS_POPUP, 0, 0, width_, height_, nullptr,
                            nullptr, hInst_, this);
    if (!hwnd_)
      return;

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0)
      dpi_ = 96;
    RebuildFonts();
    RebuildLayout();

    RECT wa{.left = 0,
            .top = 0,
            .right = GetSystemMetrics(SM_CXSCREEN),
            .bottom = GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int x = wa.left + ((wa.right - wa.left - width_) / 2);
    const int y = wa.bottom - height_ - draw::DpiScale(28, dpi_);
    RECT rc = FittedRect(wa, x, y);
    // FittedRect may have capped the scale (smaller width_/height_);
    // recenter/bottom-anchor with the final size, then fit again.
    rc.left = wa.left + ((wa.right - wa.left - width_) / 2);
    rc.top = wa.bottom - height_ - draw::DpiScale(28, dpi_);
    rc.right = rc.left + width_;
    rc.bottom = rc.top + height_;
    draw::FitRectToWorkArea(rc, wa);
    width_ = rc.right - rc.left;
    height_ = rc.bottom - rc.top;
    SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(14, dpi_));
  } else {
    // Re-fit on every show: the monitor/resolution may have changed
    // while hidden, leaving the keyboard partly off-screen.
    RECT current{};
    GetWindowRect(hwnd_, &current);
    const RECT rc = FittedRect(draw::MonitorWorkAreaForRect(current), current.left, current.top);
    SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(14, dpi_));
  }

  // Never reopen with a stale pressed/hover look from a press whose
  // button-up went elsewhere (e.g. Hide() while the mouse was down).
  pressedKeyBox_ = -1;
  pressedButtonId_ = 0;
  hoverButtonId_ = 0;
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void OskWindow::Hide() {
  if (hwnd_) {
    // Release any press capture and clear pressed/hover before the
    // hide: a hidden window cannot rely on receiving the button-up.
    // This keeps the WS_EX_NOACTIVATE semantics untouched; capture
    // never moved keyboard focus in the first place.
    pressedKeyBox_ = -1;
    pressedButtonId_ = 0;
    hoverButtonId_ = 0;
    if (GetCapture() == hwnd_) {
      ReleaseCapture();
    }
    ShowWindow(hwnd_, SW_HIDE);
  }
}

void OskWindow::Destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (fontKey_) {
    DeleteObject(fontKey_);
    fontKey_ = nullptr;
  }
  if (fontBangla_) {
    DeleteObject(fontBangla_);
    fontBangla_ = nullptr;
  }
  if (fontHint_) {
    DeleteObject(fontHint_);
    fontHint_ = nullptr;
  }
}

void OskWindow::UpdateFromSettings(const suborno::engine::SettingsState &st) {
  settings_ = st;
  desiredScalePercent_ = st.oskSizePercent;
  previewEngine_.SetSettings(st);
  if (hwnd_ && IsWindowVisible(hwnd_)) {
    RECT current{};
    GetWindowRect(hwnd_, &current);
    const RECT rc = FittedRect(draw::MonitorWorkAreaForRect(current), current.left, current.top);
    SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(8, dpi_));
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void OskWindow::OnDpiChanged(UINT newDpi, const RECT *suggested) {
  // Apply the suggested rect even when the DPI value is unchanged;
  // resizing in place left the keyboard outside the new monitor's
  // work area. FittedRect caps the effective scale to that area.
  if (newDpi != 0)
    dpi_ = newDpi;
  scalePercent_ = desiredScalePercent_;
  RebuildFonts();
  RebuildLayout();
  RECT current{};
  GetWindowRect(hwnd_, &current);
  const RECT anchor = (suggested != nullptr) ? *suggested : current;
  const RECT rc = FittedRect(draw::MonitorWorkAreaForRect(anchor), anchor.left, anchor.top);
  SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
  draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(14, dpi_));
  InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring OskWindow::ComputeBanglaLegend(const KeyDef &kd) const {
  const char ch =
      (shiftSticky_ || (capsActive_ && std::isalpha(static_cast<unsigned char>(kd.lowerChar))))
          ? kd.upperChar
          : kd.lowerChar;
  const std::string utf8 = previewEngine_.ConvertString(std::string(1, ch), false);
  const std::wstring w = draw::Utf8ToWide(utf8);
  return w.empty() ? std::wstring(1, static_cast<wchar_t>(ch)) : w;
}

std::wstring OskWindow::ComputeKeyLegend(const KeyDef &kd) const {
  if (kd.specialLabel)
    return kd.specialLabel;
  const bool shifted = shiftSticky_ ^ (capsActive_ && !settings_.ignoreCapsLock &&
                                       std::isalpha(static_cast<unsigned char>(kd.lowerChar)));
  const char activeCh = shifted ? kd.upperChar : kd.lowerChar;
  if (!settings_.imeEnabled) {
    return std::wstring(1, static_cast<wchar_t>(activeCh));
  }
  return ComputeBanglaLegend(kd);
}

void OskWindow::SendVirtualKeyClick(const KeyDef &kd) {
  if (kd.vk == VK_LSHIFT || kd.vk == VK_RSHIFT) {
    shiftSticky_ = !shiftSticky_;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }
  if (kd.vk == VK_CAPITAL) {
    capsActive_ = !capsActive_;
    INPUT in[2]{};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_CAPITAL;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = VK_CAPITAL;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }
  if (kd.vk == VK_LCONTROL || kd.vk == VK_RCONTROL) {
    ctrlSticky_ = !ctrlSticky_;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }

  std::vector<INPUT> seq;
  auto pushKey = [&](WORD vk, DWORD flags) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = flags;
    seq.push_back(in);
  };

  if (shiftSticky_)
    pushKey(VK_SHIFT, 0);
  if (ctrlSticky_)
    pushKey(VK_CONTROL, 0);
  pushKey(kd.vk, 0);
  pushKey(kd.vk, KEYEVENTF_KEYUP);
  if (ctrlSticky_)
    pushKey(VK_CONTROL, KEYEVENTF_KEYUP);
  if (shiftSticky_)
    pushKey(VK_SHIFT, KEYEVENTF_KEYUP);

  SendInput(static_cast<UINT>(seq.size()), seq.data(), sizeof(INPUT));
  if (shiftSticky_ || ctrlSticky_) {
    shiftSticky_ = false;
    ctrlSticky_ = false;
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void OskWindow::SetFocusId(int id, bool keyboard) {
  focusId_ = id;
  focusRingVisible_ = keyboard;
  InvalidateRect(hwnd_, nullptr, FALSE);
}

RECT OskWindow::FocusRect(int id) const {
  switch (id) {
  case 1:
    return rcBtnMinus_;
  case 2:
    return rcBtnPlus_;
  case 3:
    return rcBtnClose_;
  case 4:
    return rcBtnEng_;
  case 5:
    return rcBtnBangla_;
  default:
    if (id >= 100 && id - 100 < static_cast<int>(keyBoxes_.size())) {
      return keyBoxes_[static_cast<size_t>(id - 100)].rc;
    }
    return {};
  }
}

void OskWindow::MoveFocus(int direction) {
  // Tab order: size/close buttons, mode pills, then keys row by row.
  std::vector<int> order{1, 2, 3, 4, 5};
  for (size_t i = 0; i < keyBoxes_.size(); ++i) {
    order.push_back(static_cast<int>(100 + i));
  }
  const auto it = std::find(order.begin(), order.end(), focusId_);
  int index = it == order.end() ? 0 : static_cast<int>(std::distance(order.begin(), it));
  index = (index + direction + static_cast<int>(order.size())) % static_cast<int>(order.size());
  SetFocusId(order[static_cast<size_t>(index)], true);
}

void OskWindow::MoveFocusGrid(int dx, int dy) {
  if (focusId_ < 100) {
    if (dy > 0 && !keyBoxes_.empty()) {
      SetFocusId(100, true);
    } else if (dx != 0) {
      MoveFocus(dx);
    }
    return;
  }
  const int index = focusId_ - 100;
  if (index < 0 || index >= static_cast<int>(keyBoxes_.size())) {
    return;
  }
  const KeyBox &current = keyBoxes_[static_cast<size_t>(index)];
  if (dx != 0) {
    const int next =
        (index + dx + static_cast<int>(keyBoxes_.size())) % static_cast<int>(keyBoxes_.size());
    SetFocusId(100 + next, true);
    return;
  }
  const int targetRow = current.row + dy;
  if (targetRow < 0 || targetRow >= static_cast<int>(rows_.size())) {
    return;
  }
  // Nearest key in the adjacent row by horizontal center, so wide keys
  // (Space, Shift, Enter) land on the key visually above/below.
  const int centerX = (current.rc.left + current.rc.right) / 2;
  int best = -1;
  int bestDistance = 0;
  for (size_t i = 0; i < keyBoxes_.size(); ++i) {
    if (keyBoxes_[i].row != targetRow) {
      continue;
    }
    const int distance = std::abs((keyBoxes_[i].rc.left + keyBoxes_[i].rc.right) / 2 - centerX);
    if (best < 0 || distance < bestDistance) {
      best = static_cast<int>(i);
      bestDistance = distance;
    }
  }
  if (best >= 0) {
    SetFocusId(100 + best, true);
  }
}

void OskWindow::RestorePreviousFocus() {
  focusRingVisible_ = false;
  InvalidateRect(hwnd_, nullptr, FALSE);
  if (previousFocus_ && IsWindow(previousFocus_)) {
    HWND root = GetAncestor(previousFocus_, GA_ROOT);
    if (root) {
      SetForegroundWindow(root);
    }
    SetFocus(previousFocus_);
  }
}

bool OskWindow::ActivateId(int id, bool fromKeyboard) {
  switch (id) {
  case 1:
    // Floor matches the FittedRect auto-fit floor (40%): a 75%
    // floor left small monitors unable to shrink the OSK by hand
    // (581px wide at 75% vs 314px at 40%, 96 DPI).
    desiredScalePercent_ = std::max(40, desiredScalePercent_ - 15);
    break;
  case 2:
    desiredScalePercent_ = std::min(150, desiredScalePercent_ + 15);
    break;
  case 3:
    if (fromKeyboard && GetFocus() == hwnd_) {
      RestorePreviousFocus();
    }
    Hide();
    return true;
  case 4:
    if (settings_.imeEnabled && controller_) {
      controller_->ToggleImeEnabled();
    }
    return true;
  case 5:
    if (!settings_.imeEnabled && controller_) {
      controller_->ToggleImeEnabled();
    }
    return true;
  default:
    break;
  }
  if (id == 1 || id == 2) {
    settings_.oskSizePercent = desiredScalePercent_;
    auto persisted = suborno::tsf::SettingsStore::Load();
    persisted.oskSizePercent = desiredScalePercent_;
    if (suborno::tsf::SettingsStore::Save(persisted)) {
      suborno::tsf::SettingsStore::NotifySettingsChanged();
    }
    scalePercent_ = desiredScalePercent_;
    RebuildFonts();
    RebuildLayout();
    // Growing must not push keys past the work-area edge.
    RECT current{};
    GetWindowRect(hwnd_, &current);
    const RECT rc = FittedRect(draw::MonitorWorkAreaForRect(current), current.left, current.top);
    SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(14, dpi_));
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
  }
  if (id >= 100 && id - 100 < static_cast<int>(keyBoxes_.size())) {
    const KeyBox &kb = keyBoxes_[static_cast<size_t>(id - 100)];
    const KeyDef &kd = rows_[static_cast<size_t>(kb.row)][static_cast<size_t>(kb.col)];
    const bool stickyModifier = kd.vk == VK_LSHIFT || kd.vk == VK_RSHIFT || kd.vk == VK_CAPITAL ||
                                kd.vk == VK_LCONTROL || kd.vk == VK_RCONTROL;
    if (fromKeyboard && GetFocus() == hwnd_ && !stickyModifier) {
      // Keyboard activation: the synthesized keystroke must go to the
      // typing application. If there is no previous window to hand
      // focus back to, sending it would type into this window, so
      // refuse instead of silently swallowing the key.
      if (!previousFocus_ || !IsWindow(previousFocus_)) {
        return false;
      }
      RestorePreviousFocus();
    }
    pressedKeyBox_ = id - 100;
    InvalidateRect(hwnd_, nullptr, FALSE);
    SendVirtualKeyClick(kd);
    if (fromKeyboard) {
      // Keyboard activation has no mouse-up to clear the pressed look.
      pressedKeyBox_ = -1;
      InvalidateRect(hwnd_, nullptr, FALSE);
    }
    return true;
  }
  return false;
}

bool OskWindow::OnKeyDown(WPARAM key) {
  const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
  switch (key) {
  case VK_TAB:
    MoveFocus(shift ? -1 : 1);
    return true;
  case VK_LEFT:
    MoveFocusGrid(-1, 0);
    return true;
  case VK_RIGHT:
    MoveFocusGrid(1, 0);
    return true;
  case VK_UP:
    MoveFocusGrid(0, -1);
    return true;
  case VK_DOWN:
    MoveFocusGrid(0, 1);
    return true;
  case VK_HOME:
  case VK_END: {
    if (focusId_ >= 100 && focusId_ - 100 < static_cast<int>(keyBoxes_.size())) {
      const int row = keyBoxes_[static_cast<size_t>(focusId_ - 100)].row;
      int target = focusId_;
      for (size_t i = 0; i < keyBoxes_.size(); ++i) {
        if (keyBoxes_[i].row == row) {
          target = static_cast<int>(100 + i);
          if (key == VK_HOME) {
            break;
          }
        }
      }
      SetFocusId(target, true);
    }
    return true;
  }
  case VK_RETURN:
  case VK_SPACE:
    ActivateId(focusId_, true);
    return true;
  case VK_ESCAPE:
    RestorePreviousFocus();
    return true;
  default:
    return false;
  }
}

void OskWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC screenDc = BeginPaint(hwnd, &ps);
  RECT rc{};
  GetClientRect(hwnd, &rc);

  {
    draw::BufferedPaint bp(hwnd, screenDc, rc);
    HDC hdc = bp.Dc();
    const auto &pal = suborno::tsf::GetThemePalette(settings_.theme);

    draw::FillRoundRect(hdc, rc, draw::DpiScale(14, dpi_), pal.windowBg, pal.border, 1);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, pal.textPrimary);
    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, fontKey_));

    // -, +, X buttons in the pill row (no title bar in the
    // reference); the empty pill-row space between the mode pills
    // and these buttons is the drag handle.
    auto drawSysBtn = [&](const RECT &br, int id, int kind) {
      // Header ids are positive (1..3); hover ids are negative (-1..-3).
      if (pressedButtonId_ == -id || hoverButtonId_ == id) {
        const COLORREF bg = pressedButtonId_ == -id ? pal.surfaceActive : pal.surfaceHover;
        draw::FillRoundRect(hdc, br, 4, bg, bg, 0);
      }
      RECT ir = br;
      const int inset = MulDiv(draw::DpiScale(9, dpi_), scalePercent_, 100);
      InflateRect(&ir, -inset, -inset);
      if (kind == 0)
        draw::DrawMinusIcon(hdc, ir, pal.textPrimary);
      else if (kind == 1)
        draw::DrawPlusIcon(hdc, ir, pal.textPrimary);
      else
        draw::DrawCrossIcon(hdc, ir, pal.textPrimary);
    };
    drawSysBtn(rcBtnMinus_, -1, 0);
    drawSysBtn(rcBtnPlus_, -2, 1);
    drawSysBtn(rcBtnClose_, -3, 2);

    // ENG / বাংলা mode pills (reference OSK): big rounded pills,
    // top-left. Active বাংলা is the green selected fill; active ENG
    // is a raised surface with danger text/border so the English
    // state is unmistakable without a red fill that would fight the
    // corner legends. Pressed adds a focus-ring outline on top of
    // either state; hover only lifts the inactive pill.
    auto drawModePill = [&](const RECT &pr, const wchar_t *lbl, bool active, bool banglaPill,
                            bool hov, bool pressed) {
      COLORREF bg = hov ? pal.surfaceHover : pal.keyBg;
      COLORREF bd = pal.keyBorder;
      COLORREF fg = pal.textSecondary;
      int bdWidth = 1;
      if (active && banglaPill) {
        bg = pal.selectedBg;
        bd = pal.selectedBg;
        fg = pal.selectedText;
      } else if (active) {
        bg = pal.surfaceActive;
        bd = pal.danger;
        // Danger text on surfaceActive fails contrast in the Green
        // theme (pale pink on mid green); the thick danger border
        // carries the state, the label stays textPrimary.
        fg = pal.textPrimary;
        bdWidth = std::max(2, draw::DpiScale(2, dpi_));
      }
      if (pressed) {
        bd = pal.focusRing;
        bdWidth = std::max(2, draw::DpiScale(2, dpi_));
        if (!active) {
          bg = pal.surfaceActive;
          fg = pal.textPrimary;
        }
      }
      draw::FillRoundRect(hdc, pr, (pr.bottom - pr.top) / 2, bg, bd, bdWidth);
      SetTextColor(hdc, fg);
      RECT tr = pr;
      DrawTextW(hdc, lbl, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    };
    drawModePill(rcBtnEng_, L"ENG", !settings_.imeEnabled, false, hoverButtonId_ == -4,
                 pressedButtonId_ == 4);
    SelectObject(hdc, fontBangla_);
    drawModePill(rcBtnBangla_, L"\u09AC\u09BE\u0982\u09B2\u09BE", settings_.imeEnabled, true,
                 hoverButtonId_ == -5, pressedButtonId_ == 5);

    // Key grid (reference OSK): wide rounded keys with a soft drop
    // shadow in the gap, the English letter large in the centre and
    // the Bangla letter small in the top-right corner (keySubText,
    // the brand red). Layout, hit-testing and typing are untouched;
    // only the paint changes. States stay distinct: hover lifts to
    // surfaceHover with an accent edge, a latched modifier
    // (Shift/Caps/Ctrl) takes the selected fill, and a pressed key
    // takes the accent fill with its shadow collapsed.
    const int rad = MulDiv(draw::DpiScale(10, dpi_), scalePercent_, 100);
    const int shadowDy = std::max(1, MulDiv(draw::DpiScale(2, dpi_), scalePercent_, 100));
    for (size_t i = 0; i < keyBoxes_.size(); ++i) {
      const auto &kb = keyBoxes_[i];
      const auto &kd = rows_[static_cast<size_t>(kb.row)][static_cast<size_t>(kb.col)];
      const bool activeMod = ((kd.vk == VK_LSHIFT || kd.vk == VK_RSHIFT) && shiftSticky_) ||
                             (kd.vk == VK_CAPITAL && capsActive_) ||
                             ((kd.vk == VK_LCONTROL || kd.vk == VK_RCONTROL) && ctrlSticky_);
      const bool hovered = (hoverButtonId_ == static_cast<int>(100 + i));
      const bool pressed = (pressedKeyBox_ == static_cast<int>(i));

      RECT face = kb.rc;
      if (pressed) {
        face.top += shadowDy;
      } else {
        RECT shadow = kb.rc;
        shadow.top += shadowDy;
        shadow.bottom += shadowDy;
        draw::FillRoundRect(hdc, shadow, rad, pal.border, pal.border, 0);
      }
      const COLORREF bg = pressed     ? pal.accent
                          : activeMod ? pal.selectedBg
                          : hovered   ? pal.surfaceHover
                                      : pal.keyBg;
      const COLORREF bd = hovered && !pressed && !activeMod ? pal.accent : pal.keyBorder;
      const COLORREF fg = pressed ? pal.accentText : activeMod ? pal.selectedText : pal.keyText;
      draw::FillRoundRect(hdc, face, rad, bg, bd, 1);

      // Centre legend: the English/special label, always. Shift/Caps
      // state follows the same rule ComputeKeyLegend used for the
      // English branch, so the face never disagrees with typing.
      std::wstring legend;
      if (kd.specialLabel) {
        legend = kd.specialLabel;
      } else {
        const bool shifted =
            shiftSticky_ ^ (capsActive_ && !settings_.ignoreCapsLock &&
                            std::isalpha(static_cast<unsigned char>(kd.lowerChar)));
        legend = std::wstring(1, static_cast<wchar_t>(shifted ? kd.upperChar : kd.lowerChar));
      }
      SetTextColor(hdc, fg);
      SelectObject(hdc, fontKey_);
      if (kd.specialLabel && HasSpecialKeyIcon(kd.vk)) {
        RECT measure{0, 0, 0, 0};
        DrawTextW(hdc, legend.c_str(), -1, &measure, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        const int iconW = MulDiv(draw::DpiScale(16, dpi_), scalePercent_, 100);
        const int iconH = MulDiv(draw::DpiScale(13, dpi_), scalePercent_, 100);
        const int iconGap = MulDiv(draw::DpiScale(5, dpi_), scalePercent_, 100);
        const int groupW = iconW + iconGap + (measure.right - measure.left);
        const int groupX = face.left + ((face.right - face.left) - groupW) / 2;
        const int midY = (face.top + face.bottom) / 2;
        DrawSpecialKeyIcon(hdc,
                           {.left = groupX,
                            .top = midY - iconH / 2,
                            .right = groupX + iconW,
                            .bottom = midY + iconH / 2},
                           kd.vk, fg,
                           std::max(1, MulDiv(draw::DpiScale(1, dpi_), scalePercent_, 100) +
                                           (scalePercent_ >= 125 ? 1 : 0)));
        RECT tr{.left = groupX + iconW + iconGap,
                .top = face.top,
                .right = face.right,
                .bottom = face.bottom};
        DrawTextW(hdc, legend.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
      } else {
        RECT tr = face;
        DrawTextW(hdc, legend.c_str(), -1, &tr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
      }

      // Corner legend: what this key types in Bangla mode, small and
      // red in the top-right corner, shown in both modes as a
      // preview (the reference always shows it). On a
      // selected/pressed face the red would vanish, so it follows
      // the face foreground there.
      if (kd.lowerChar != 0 && !kd.specialLabel) {
        SelectObject(hdc, fontHint_);
        SetTextColor(hdc, (pressed || activeMod) ? fg : pal.keySubText);
        const int inset = std::max(3, MulDiv(draw::DpiScale(5, dpi_), scalePercent_, 100));
        RECT hrc{.left = face.left + inset,
                 .top = face.top + shadowDy,
                 .right = face.right - inset,
                 .bottom = face.bottom};
        const std::wstring bangla = ComputeBanglaLegend(kd);
        DrawTextW(hdc, bangla.c_str(), -1, &hrc, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
      }
    }

    // Keyboard focus ring (BUG-008): accent outline around the focused
    // control, shown only for keyboard navigation while we hold focus.
    if (focusRingVisible_ && GetFocus() == hwnd) {
      RECT ring = FocusRect(focusId_);
      if (!IsRectEmpty(&ring)) {
        InflateRect(&ring, 1, 1);
        HPEN pen = CreatePen(PS_SOLID, std::max(1, draw::DpiScale(2, dpi_)), pal.focusRing);
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        RoundRect(hdc, ring.left, ring.top, ring.right, ring.bottom, draw::DpiScale(10, dpi_),
                  draw::DpiScale(10, dpi_));
        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
      }
    }

    SelectObject(hdc, oldF);
  }
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK OskWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  OskWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<OskWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<OskWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): the provider rebuilds this list
    // on every getter, so state never goes stale. The guard keeps a
    // provider that outlives the window from touching freed state.
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<OskWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      std::vector<AccessibilityElement> elements;
      elements.reserve(self->keyBoxes_.size() + 5);
      elements.push_back({.id = 1,
                          .name = L"Decrease keyboard size",
                          .bounds = self->rcBtnMinus_,
                          .controlType = UIA_ButtonControlTypeId});
      elements.push_back({.id = 2,
                          .name = L"Increase keyboard size",
                          .bounds = self->rcBtnPlus_,
                          .controlType = UIA_ButtonControlTypeId});
      elements.push_back({.id = 3,
                          .name = L"Close on-screen keyboard",
                          .bounds = self->rcBtnClose_,
                          .controlType = UIA_ButtonControlTypeId});
      elements.push_back({.id = 4,
                          .name = L"Switch to English mode",
                          .bounds = self->rcBtnEng_,
                          .controlType = UIA_ButtonControlTypeId});
      elements.push_back({.id = 5,
                          .name = L"Switch to Bangla mode",
                          .bounds = self->rcBtnBangla_,
                          .controlType = UIA_ButtonControlTypeId});
      for (size_t i = 0; i < self->keyBoxes_.size(); ++i) {
        const auto &keyBox = self->keyBoxes_[i];
        const auto &key =
            self->rows_[static_cast<size_t>(keyBox.row)][static_cast<size_t>(keyBox.col)];
        elements.push_back({.id = static_cast<int>(100 + i),
                            .name = L"Key " + self->ComputeKeyLegend(key),
                            .bounds = keyBox.rc,
                            .controlType = UIA_ButtonControlTypeId});
      }
      for (auto &element : elements) {
        element.keyboardFocusable = true;
        element.hasKeyboardFocus = element.id == self->focusId_;
      }
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"Suborno On-Screen Keyboard",
                                     buildElements, result)) {
      return result;
    }
  }

  switch (msg) {
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_ERASEBKGND:
    return 1;
  case WM_DPICHANGED:
    self->OnDpiChanged(HIWORD(wParam), reinterpret_cast<const RECT *>(lParam));
    return 0;
  case WM_DISPLAYCHANGE: {
    // Monitor unplugged/resolution changed: a keyboard left lost or
    // clipped outside every work area is refit through the DPI path
    // (scale re-capped to the nearest work area, SWP_NOACTIVATE so
    // typing focus stays in the host application); a still-visible
    // position, including a multi-monitor straddle, is left exactly
    // as placed.
    RECT current{};
    if (GetWindowRect(hwnd, &current) && !draw::RectMostlyVisibleOnWorkAreas(current)) {
      self->OnDpiChanged(GetDpiForWindow(hwnd), nullptr);
    }
    return 0;
  }
  case WM_CAPTURECHANGED:
    // Capture was taken away (Alt+Tab, another window, system dialog):
    // the matching WM_LBUTTONUP will never arrive here, so end any
    // drag/pressed state now instead of sticking to the mouse. Hover
    // clears too when another window took capture; our own
    // ReleaseCapture in WM_LBUTTONUP reports no new capture window
    // (lParam null) and the mouse is still over the key/button, so
    // hover must survive that re-entry. No ReleaseCapture here:
    // capture is already gone.
    if (reinterpret_cast<HWND>(lParam) != hwnd) {
      const bool hoverStale = lParam != 0 && self->hoverButtonId_ != 0;
      if (self->dragging_ || self->pressedKeyBox_ != -1 || self->pressedButtonId_ != 0 ||
          hoverStale) {
        self->dragging_ = false;
        self->pressedKeyBox_ = -1;
        self->pressedButtonId_ = 0;
        if (hoverStale) {
          self->hoverButtonId_ = 0;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      }
    }
    return 0;
  case WM_CANCELMODE:
    if (self->dragging_ || self->pressedKeyBox_ != -1 || self->pressedButtonId_ != 0 ||
        self->hoverButtonId_ != 0) {
      self->dragging_ = false;
      self->pressedKeyBox_ = -1;
      self->pressedButtonId_ = 0;
      self->hoverButtonId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_MOUSEMOVE: {
    if (self->dragging_) {
      POINT cur{};
      GetCursorPos(&cur);
      SetWindowPos(hwnd, HWND_TOPMOST, self->dragStartWin_.x + (cur.x - self->dragStartCursor_.x),
                   self->dragStartWin_.y + (cur.y - self->dragStartCursor_.y), 0, 0,
                   SWP_NOSIZE | SWP_NOACTIVATE);
      return 0;
    }
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    int newHover = 0;
    if (PtInRect(&self->rcBtnMinus_, pt))
      newHover = -1;
    else if (PtInRect(&self->rcBtnPlus_, pt))
      newHover = -2;
    else if (PtInRect(&self->rcBtnClose_, pt))
      newHover = -3;
    else if (PtInRect(&self->rcBtnEng_, pt))
      newHover = -4;
    else if (PtInRect(&self->rcBtnBangla_, pt))
      newHover = -5;
    else {
      for (size_t i = 0; i < self->keyBoxes_.size(); ++i) {
        if (PtInRect(&self->keyBoxes_[i].rc, pt)) {
          newHover = static_cast<int>(100 + i);
          break;
        }
      }
    }
    if (newHover != self->hoverButtonId_) {
      self->hoverButtonId_ = newHover;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    TRACKMOUSEEVENT tme{.cbSize = sizeof(TRACKMOUSEEVENT),
                        .dwFlags = TME_LEAVE,
                        .hwndTrack = hwnd,
                        .dwHoverTime = 0};
    TrackMouseEvent(&tme);
    return 0;
  }
  case WM_MOUSELEAVE:
    if (self->hoverButtonId_ != 0 || self->pressedButtonId_ != 0 || self->pressedKeyBox_ != -1) {
      self->hoverButtonId_ = 0;
      self->pressedKeyBox_ = -1;
      self->pressedButtonId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    int hitId = 0;
    if (PtInRect(&self->rcBtnMinus_, pt))
      hitId = 1;
    else if (PtInRect(&self->rcBtnPlus_, pt))
      hitId = 2;
    else if (PtInRect(&self->rcBtnClose_, pt))
      hitId = 3;
    else if (PtInRect(&self->rcBtnEng_, pt))
      hitId = 4;
    else if (PtInRect(&self->rcBtnBangla_, pt))
      hitId = 5;
    else {
      for (size_t i = 0; i < self->keyBoxes_.size(); ++i) {
        if (PtInRect(&self->keyBoxes_[i].rc, pt)) {
          hitId = static_cast<int>(100 + i);
          break;
        }
      }
    }
    if (hitId != 0) {
      if (hitId >= 1 && hitId <= 5) {
        self->pressedButtonId_ = hitId;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      // Mirror the click in the virtual focus model without taking
      // real keyboard focus away from the typing application.
      self->SetFocusId(hitId, false);
      // Capture before activating (still on button-down, timing
      // unchanged) so the button-up ends the pressed look even when
      // released outside this NOACTIVATE window. SetCapture neither
      // activates the window nor moves keyboard focus, and the
      // synthesized keystroke in ActivateId is keyboard input, which
      // mouse capture does not redirect. Close releases capture
      // again inside Hide(), before the window hides.
      SetCapture(hwnd);
      self->ActivateId(hitId, false);
      return 0;
    }
    if (pt.y <= self->rcBtnEng_.bottom + draw::DpiScale(6, self->dpi_)) {
      self->dragging_ = true;
      GetCursorPos(&self->dragStartCursor_);
      RECT wr{};
      GetWindowRect(hwnd, &wr);
      self->dragStartWin_ = {.x = wr.left, .y = wr.top};
      SetCapture(hwnd);
    }
    return 0;
  }
  case WM_LBUTTONUP: {
    // Snapshot and clear before ReleaseCapture: it synchronously
    // sends WM_CAPTURECHANGED, whose reset must not eat this state.
    const bool wasDragging = self->dragging_;
    const bool wasPressed = self->pressedKeyBox_ != -1 || self->pressedButtonId_ != 0;
    self->dragging_ = false;
    self->pressedKeyBox_ = -1;
    self->pressedButtonId_ = 0;
    if (GetCapture() == hwnd) {
      ReleaseCapture();
    }
    if (wasDragging || wasPressed) {
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  }
  case WM_KEYDOWN:
    if (self->OnKeyDown(wParam)) {
      return 0;
    }
    break;
  case WM_SETFOCUS:
    if (reinterpret_cast<HWND>(wParam) != hwnd) {
      self->previousFocus_ = reinterpret_cast<HWND>(wParam);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case WM_KILLFOCUS:
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case kAccessibilitySetFocusMessage:
    // WM_SETFOCUS may carry no previous window when UIA SetFocus came
    // from another thread's queue; the foreground window is then the
    // best record of where focus should return to.
    if (!self->previousFocus_ || !IsWindow(self->previousFocus_)) {
      HWND foreground = GetForegroundWindow();
      if (foreground && foreground != hwnd) {
        self->previousFocus_ = foreground;
      }
    }
    self->SetFocusId(static_cast<int>(wParam), true);
    return 0;
  case WM_PAINT:
    self->OnPaint(hwnd);
    return 0;
  default:
    break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace suborno::app
