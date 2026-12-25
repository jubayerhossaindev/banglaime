// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "WelcomeWindow.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "../../src/core/common/SubornoVersion.h"
#include "AccessibilityProvider.h"
#include "AppController.h"
#include "Theme.h"
#include "ThemeDraw.h"
#include "tsf/SettingsStore.h"

namespace suborno::app {

namespace {
constexpr wchar_t kWelcomeClassName[] = L"SubornoWelcomeWindow";
constexpr UINT_PTR kAnimTimerId = 1;
constexpr int kBaseWidth = 660;
constexpr int kBaseHeight = 560;
constexpr int kHeroHeight = 196;

// Control ids: 1 close, 10..13 layout pills, 20 typing edit, 30 start,
// 31 later. Tab order: Start, Later, layout pills, typing edit, Close.
constexpr int kIdClose = 1;
constexpr int kIdPillFirst = 10;
constexpr int kIdEdit = 20;
constexpr int kIdStart = 30;
constexpr int kIdLater = 31;

constexpr suborno::engine::LayoutId kLayouts[4] = {
    suborno::engine::LayoutId::AvroPhonetic, suborno::engine::LayoutId::Khipro,
    suborno::engine::LayoutId::National, suborno::engine::LayoutId::Probhat};
constexpr const wchar_t *kLayoutNames[4] = {L"Avro", L"Khipro", L"National", L"Probhat"};

constexpr COLORREF kHeroGreen = RGB(6, 43, 28);
constexpr COLORREF kHeroGreenLight = RGB(10, 61, 40);

COLORREF LerpColor(COLORREF a, COLORREF b, double t) {
  const int r = static_cast<int>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t);
  const int g = static_cast<int>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t);
  const int bl = static_cast<int>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t);
  return RGB(r, g, bl);
}

void FillRectColor(HDC hdc, const RECT &rc, COLORREF color) {
  HBRUSH brush = CreateSolidBrush(color);
  FillRect(hdc, &rc, brush);
  DeleteObject(brush);
}

// Reduced motion: Windows "animate controls" off, or the user's own
// Reduce Animation setting, means no timer at all -- the falling
// letters are painted once, still. Light on a 4 GB PC either way.
bool WelcomeMotionAllowed() {
  BOOL enabled = TRUE;
  if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) != FALSE &&
      enabled == FALSE) {
    return false;
  }
  return !suborno::tsf::SettingsStore::Load().reduceAnimation;
}

// One filled petal/leaf: a pointed bezier leaf from (cx, cy) toward
// angleDeg. Native GDI paths only -- no image asset, no dependency.
void DrawPetal(HDC hdc, double cx, double cy, double length, double width, double angleDeg,
               COLORREF color) {
  const double a = angleDeg * 3.141592653589793 / 180.0;
  const double dx = std::cos(a);
  const double dy = std::sin(a);
  const double px = -dy;
  const double py = dx;
  const POINT tip{.x = static_cast<LONG>(cx + dx * length),
                  .y = static_cast<LONG>(cy + dy * length)};
  const POINT c1{.x = static_cast<LONG>(cx + dx * length * 0.45 + px * width),
                 .y = static_cast<LONG>(cy + dy * length * 0.45 + py * width)};
  const POINT c2{.x = static_cast<LONG>(cx + dx * length * 0.45 - px * width),
                 .y = static_cast<LONG>(cy + dy * length * 0.45 - py * width)};
  const POINT base{.x = static_cast<LONG>(cx), .y = static_cast<LONG>(cy)};
  HBRUSH brush = CreateSolidBrush(color);
  HGDIOBJ oldBrush = SelectObject(hdc, brush);
  HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
  BeginPath(hdc);
  MoveToEx(hdc, base.x, base.y, nullptr);
  const POINT curve1[3] = {c1, tip, tip};
  PolyBezierTo(hdc, curve1, 3);
  const POINT curve2[3] = {c2, base, base};
  PolyBezierTo(hdc, curve2, 3);
  CloseFigure(hdc);
  EndPath(hdc);
  FillPath(hdc);
  SelectObject(hdc, oldPen);
  SelectObject(hdc, oldBrush);
  DeleteObject(brush);
}

// A six-petal lily like the reference welcome artwork (pink and white
// blooms at the hero's right edge), with stamen dots at the centre.
void DrawLily(HDC hdc, double cx, double cy, double length, COLORREF outer, COLORREF inner) {
  for (int i = 0; i < 6; ++i) {
    DrawPetal(hdc, cx, cy, length, length * 0.30, -90.0 + i * 60.0, outer);
  }
  for (int i = 0; i < 6; ++i) {
    DrawPetal(hdc, cx, cy, length * 0.62, length * 0.20, -60.0 + i * 60.0, inner);
  }
  HBRUSH dot = CreateSolidBrush(RGB(214, 144, 32));
  HGDIOBJ oldBrush = SelectObject(hdc, dot);
  HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
  const int r = std::max(2, static_cast<int>(length * 0.07));
  for (int i = 0; i < 5; ++i) {
    const double a = i * 72.0 * 3.141592653589793 / 180.0;
    const int x = static_cast<int>(cx + std::cos(a) * length * 0.22);
    const int y = static_cast<int>(cy + std::sin(a) * length * 0.22);
    Ellipse(hdc, x - r, y - r, x + r, y + r);
  }
  SelectObject(hdc, oldPen);
  SelectObject(hdc, oldBrush);
  DeleteObject(dot);
}

// Faint keyboard keys fading into the hero's lower-right corner, as in
// the reference. Rows step left as they descend, suggesting the
// reference's perspective without a bitmap.
void DrawKeyboardBackdrop(HDC hdc, int heroW, int heroH, int unit, HFONT font, COLORREF keyFill,
                          COLORREF keyEdge, COLORREF keyText) {
  static constexpr const wchar_t *kKeys[3][4] = {
      {L"অ", L"আ", L"ই", L"ঈ"}, {L"ক", L"খ", L"গ", L"ঘ"}, {L"ট", L"ত", L"ন", L"প"}};
  const int saved = SaveDC(hdc);
  IntersectClipRect(hdc, 0, 0, heroW, heroH);
  SelectObject(hdc, font);
  SetTextColor(hdc, keyText);
  const int keyW = unit * 46;
  const int keyH = unit * 30;
  const int gap = unit * 6;
  for (int row = 0; row < 3; ++row) {
    const int y = heroH - unit * 34 - (2 - row) * (keyH + gap);
    const int x0 = heroW - unit * 208 - row * unit * 20;
    for (int col = 0; col < 4; ++col) {
      RECT key{.left = x0 + col * (keyW + gap),
               .top = y,
               .right = x0 + col * (keyW + gap) + keyW,
               .bottom = y + keyH};
      HBRUSH brush = CreateSolidBrush(keyFill);
      HPEN pen = CreatePen(PS_SOLID, 1, keyEdge);
      HGDIOBJ oldBrush = SelectObject(hdc, brush);
      HGDIOBJ oldPen = SelectObject(hdc, pen);
      RoundRect(hdc, key.left, key.top, key.right, key.bottom, unit * 8, unit * 8);
      SelectObject(hdc, oldPen);
      SelectObject(hdc, oldBrush);
      DeleteObject(pen);
      DeleteObject(brush);
      DrawTextW(hdc, kKeys[row][col], -1, &key, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
  }
  RestoreDC(hdc, saved);
}

// The typing edit is a real native control so TSF composition works in it.
// Tab/Shift+Tab leave the edit into the window's virtual focus order and
// Escape defers the welcome, matching the other surfaces (BUG-008).
LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR /*subclassId*/, DWORD_PTR refData) {
  auto *self = reinterpret_cast<WelcomeWindow *>(refData);
  if (msg == WM_NCDESTROY) {
    RemoveWindowSubclass(hwnd, EditSubclassProc, 1);
  }
  if (self && msg == WM_PAINT) {
    const LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
    self->PaintEditPlaceholder(hwnd);
    return result;
  }
  if (self && msg == WM_KEYDOWN && (wParam == VK_TAB || wParam == VK_ESCAPE)) {
    // Route through the parent window procedure's focus model.
    SendMessageW(GetParent(hwnd), WM_KEYDOWN, wParam, lParam);
    return 0;
  }
  return DefSubclassProc(hwnd, msg, wParam, lParam);
}
} // namespace

WelcomeWindow::WelcomeWindow(HINSTANCE hInst, IAppController *controller)
    : hInst_(hInst), controller_(controller) {}

WelcomeWindow::~WelcomeWindow() {
  Destroy();
}

void WelcomeWindow::RebuildFonts() {
  HFONT *fonts[] = {&fontTitle_, &fontSubtitle_, &fontSlogan_, &fontBody_,
                    &fontSmall_, &fontSun_,      &fontEdit_};
  for (HFONT *font : fonts) {
    if (*font) {
      DeleteObject(*font);
      *font = nullptr;
    }
  }
  fontTitle_ = draw::CreateUiFont(dpi_, 34, FW_BOLD, L"Nirmala UI");
  fontSubtitle_ = draw::CreateUiFont(dpi_, 16, FW_BOLD, L"Nirmala UI");
  fontSlogan_ = draw::CreateUiFont(dpi_, 13, FW_SEMIBOLD, L"Nirmala UI");
  fontBody_ = draw::CreateUiFont(dpi_, 11, FW_SEMIBOLD, L"Nirmala UI");
  fontSmall_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Nirmala UI");
  fontSun_ = draw::CreateUiFont(dpi_, 54, FW_BOLD, L"Nirmala UI");
  fontEdit_ = draw::CreateUiFont(dpi_, 13, FW_NORMAL, L"Nirmala UI");
}

void WelcomeWindow::LayoutControls() {
  auto s = [this](int px) { return draw::DpiScale(px, dpi_); };
  width_ = s(kBaseWidth);
  height_ = s(kBaseHeight);
  rcClose_ = {.left = width_ - s(44), .top = s(8), .right = width_ - s(8), .bottom = s(44)};
  const int pillY = s(318);
  const int pillH = s(38);
  const int pillGap = s(10);
  const int pillW = (width_ - s(64) - pillGap * 3) / 4;
  for (int i = 0; i < 4; ++i) {
    const int x = s(32) + i * (pillW + pillGap);
    rcPills_[i] = {.left = x, .top = pillY, .right = x + pillW, .bottom = pillY + pillH};
  }
  rcEdit_ = {.left = s(32), .top = s(398), .right = width_ - s(32), .bottom = s(446)};
  rcStart_ = {
      .left = width_ - s(32) - s(168), .top = s(486), .right = width_ - s(32), .bottom = s(530)};
  rcLater_ = {.left = width_ - s(32) - s(168) - s(12) - s(128),
              .top = s(486),
              .right = width_ - s(32) - s(168) - s(12),
              .bottom = s(530)};
  if (hwndEdit_) {
    SetWindowPos(hwndEdit_, nullptr, rcEdit_.left + s(8), rcEdit_.top + s(6),
                 (rcEdit_.right - rcEdit_.left) - s(16), (rcEdit_.bottom - rcEdit_.top) - s(12),
                 SWP_NOZORDER);
    SendMessageW(hwndEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(fontEdit_), TRUE);
  }
}

void WelcomeWindow::Show(suborno::engine::ThemeId theme, suborno::engine::LayoutId layout,
                         suborno::engine::TypingStyle style, std::function<void()> onFinished) {
  theme_ = theme;
  layout_ = layout;
  style_ = style;
  onFinished_ = std::move(onFinished);
  finished_ = false;

  if (!hwnd_) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = WelcomeWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWelcomeClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, kWelcomeClassName, L"সুবর্ণ — স্বাগতম", WS_POPUP, 0, 0,
                            kBaseWidth, kBaseHeight, nullptr, nullptr, hInst_, this);
    if (!hwnd_) {
      Finish();
      return;
    }
    hwndEdit_ =
        CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0,
                        10, 10, hwnd_, nullptr, hInst_, nullptr);
    if (hwndEdit_) {
      SetWindowSubclass(hwndEdit_, EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
      // No EM_SETCUEBANNER: its system grey placeholder measured
      // ~3.4:1 in the screenshot audit. PaintEditPlaceholder draws
      // the same text in textSecondary, which passes WCAG AA.
    }
  }

  RECT wa{.left = 0,
          .top = 0,
          .right = GetSystemMetrics(SM_CXSCREEN),
          .bottom = GetSystemMetrics(SM_CYSCREEN)};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  // Refresh on every Show (this window re-centers every Show): cap the
  // effective DPI so the fixed 660x560 layout fits the work area whole
  // (e.g. 200% on a 1366x768 laptop) instead of centering off-screen,
  // and pick up a DPI change that happened while hidden.
  dpi_ = draw::FitDpiForLogicalSize(GetDpiForWindow(hwnd_), kBaseWidth, kBaseHeight, wa);
  RebuildFonts();
  LayoutControls();
  RECT rc{.left = wa.left + ((wa.right - wa.left - width_) / 2),
          .top = wa.top + ((wa.bottom - wa.top - height_) / 2),
          .right = 0,
          .bottom = 0};
  rc.right = rc.left + width_;
  rc.bottom = rc.top + height_;
  draw::FitRectToWorkArea(rc, wa);
  width_ = rc.right - rc.left;
  height_ = rc.bottom - rc.top;
  SetWindowPos(hwnd_, nullptr, rc.left, rc.top, width_, height_, SWP_NOZORDER);
  draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(14, dpi_));

  focusId_ = kIdStart;
  focusRingVisible_ = true;
  hoverId_ = 0;
  ShowWindow(hwnd_, SW_SHOWNORMAL);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
  if (WelcomeMotionAllowed()) {
    SetTimer(hwnd_, kAnimTimerId, 80, nullptr);
  } else {
    KillTimer(hwnd_, kAnimTimerId);
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void WelcomeWindow::Finish() {
  if (hwnd_) {
    KillTimer(hwnd_, kAnimTimerId);
    // Release any press capture and clear hover before the hide: a
    // hidden window cannot rely on receiving the button-up.
    hoverId_ = 0;
    if (GetCapture() == hwnd_) {
      ReleaseCapture();
    }
    ShowWindow(hwnd_, SW_HIDE);
  }
  if (!finished_) {
    finished_ = true;
    if (onFinished_) {
      auto callback = std::move(onFinished_);
      onFinished_ = nullptr;
      callback();
    }
  }
}

void WelcomeWindow::SelectLayout(int index, bool notifyController) {
  if (index < 0 || index >= 4)
    return;
  layout_ = kLayouts[index];
  if (notifyController && controller_) {
    controller_->SetLayoutAndStyle(layout_, style_);
  }
  if (hwnd_)
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void WelcomeWindow::Activate(int id) {
  if (id >= kIdPillFirst && id < kIdPillFirst + 4) {
    SelectLayout(id - kIdPillFirst, true);
    return;
  }
  switch (id) {
  case kIdClose:
  case kIdLater:
    Finish();
    break;
  case kIdStart: {
    int index = 0;
    for (int i = 0; i < 4; ++i) {
      if (kLayouts[i] == layout_)
        index = i;
    }
    SelectLayout(index, true);
    Finish();
    break;
  }
  default:
    break;
  }
}

void WelcomeWindow::SetFocusId(int id, bool keyboard) {
  focusId_ = id;
  focusRingVisible_ = keyboard;
  if (id == kIdEdit && hwndEdit_) {
    SetFocus(hwndEdit_);
  } else if (hwnd_ && GetFocus() == hwndEdit_) {
    SetFocus(hwnd_);
  }
  if (hwnd_)
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool WelcomeWindow::OnKeyDown(WPARAM key) {
  const int order[] = {kIdStart,         kIdLater,         kIdPillFirst, kIdPillFirst + 1,
                       kIdPillFirst + 2, kIdPillFirst + 3, kIdEdit,      kIdClose};
  constexpr int kOrderCount = 8;
  if (key == VK_TAB) {
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    int index = 0;
    for (int i = 0; i < kOrderCount; ++i) {
      if (order[i] == focusId_)
        index = i;
    }
    index = (index + (shift ? kOrderCount - 1 : 1)) % kOrderCount;
    SetFocusId(order[index], true);
    return true;
  }
  if (key == VK_ESCAPE) {
    Finish();
    return true;
  }
  if (focusId_ >= kIdPillFirst && focusId_ < kIdPillFirst + 4 &&
      (key == VK_LEFT || key == VK_RIGHT)) {
    int index = focusId_ - kIdPillFirst + (key == VK_RIGHT ? 1 : 3);
    index %= 4;
    SetFocusId(kIdPillFirst + index, true);
    SelectLayout(index, true);
    return true;
  }
  if ((key == VK_RETURN || key == VK_SPACE) && focusId_ != kIdEdit) {
    Activate(focusId_);
    return true;
  }
  return false;
}

void WelcomeWindow::PaintEditPlaceholder(HWND edit) {
  if (GetWindowTextLengthW(edit) != 0) {
    return;
  }
  const auto &pal = suborno::tsf::GetThemePalette(theme_);
  HDC hdc = GetDC(edit);
  if (!hdc) {
    return;
  }
  RECT rc{};
  GetClientRect(edit, &rc);
  rc.left += draw::DpiScale(2, dpi_);
  SelectObject(hdc, fontEdit_);
  SetBkMode(hdc, TRANSPARENT);
  SetTextColor(hdc, pal.textSecondary);
  DrawTextW(hdc, L"আমার সোনার বাংলা আমি তোমায় ভালোবাসি", -1, &rc,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  ReleaseDC(edit, hdc);
}

void WelcomeWindow::Destroy() {
  if (hwnd_) {
    KillTimer(hwnd_, kAnimTimerId);
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    hwndEdit_ = nullptr;
  }
  HFONT *fonts[] = {&fontTitle_, &fontSubtitle_, &fontSlogan_, &fontBody_,
                    &fontSmall_, &fontSun_,      &fontEdit_};
  for (HFONT *font : fonts) {
    if (*font) {
      DeleteObject(*font);
      *font = nullptr;
    }
  }
}

void WelcomeWindow::RefreshTheme(suborno::engine::ThemeId theme) {
  theme_ = theme;
  if (hwnd_ && IsWindowVisible(hwnd_))
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void WelcomeWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC screenDc = BeginPaint(hwnd, &ps);
  RECT rc{};
  GetClientRect(hwnd, &rc);
  {
    draw::BufferedPaint bp(hwnd, screenDc, rc);
    HDC hdc = bp.Dc();
    const auto &pal = suborno::tsf::GetThemePalette(theme_);
    auto s = [this](int px) { return draw::DpiScale(px, dpi_); };
    SetBkMode(hdc, TRANSPARENT);

    // Body.
    FillRectColor(hdc, rc, pal.windowBg);

    // Hero, following the reference welcome artwork: a light field
    // (deep green in the dark theme), the split red/green স logo at
    // the left, সুবর্ণ / বাংলা কীবোর্ড, the two-colour slogan, lilies
    // and a faint keyboard at the right, Bangla letters falling like
    // leaves. Only "সুবর্ণ" is named -- no IME, no shortcut text.
    const int heroH = s(kHeroHeight);
    const bool dark = pal.isDark;
    const COLORREF heroTop = dark ? kHeroGreen : RGB(255, 255, 255);
    const COLORREF heroBottom = dark ? kHeroGreenLight : RGB(232, 246, 236);
    constexpr int kBands = 32;
    for (int i = 0; i < kBands; ++i) {
      RECT band{.left = 0,
                .top = heroH * i / kBands,
                .right = width_,
                .bottom = heroH * (i + 1) / kBands + 1};
      FillRectColor(hdc, band, LerpColor(heroTop, heroBottom, i / double(kBands - 1)));
    }
    // Soft mint wash behind the flowers, top-right.
    {
      HBRUSH wash = CreateSolidBrush(dark ? RGB(14, 74, 48) : RGB(214, 240, 222));
      HGDIOBJ oldBrush = SelectObject(hdc, wash);
      HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
      Ellipse(hdc, width_ - s(300), -s(120), width_ + s(80), s(190));
      SelectObject(hdc, oldPen);
      SelectObject(hdc, oldBrush);
      DeleteObject(wash);
    }

    DrawKeyboardBackdrop(hdc, width_, heroH, std::max(1, s(1)), fontSmall_,
                         dark ? RGB(16, 66, 44) : RGB(250, 252, 250),
                         dark ? RGB(28, 92, 62) : RGB(203, 224, 210),
                         dark ? RGB(120, 170, 135) : RGB(122, 148, 130));

    // Leaves, then the pink and white lilies.
    const double unit = dpi_ / 96.0;
    DrawPetal(hdc, width_ - s(150), s(150), s(96), s(17), -38.0,
              dark ? RGB(22, 96, 60) : RGB(150, 205, 168));
    DrawPetal(hdc, width_ - s(96), s(168), s(88), s(15), -72.0,
              dark ? RGB(18, 82, 52) : RGB(122, 190, 146));
    DrawPetal(hdc, width_ - s(196), s(128), s(74), s(13), -12.0,
              dark ? RGB(26, 106, 66) : RGB(176, 220, 188));
    DrawLily(hdc, width_ - s(92), s(58), 46.0 * unit, RGB(246, 168, 184), RGB(251, 211, 220));
    DrawLily(hdc, width_ - s(142), s(112), 38.0 * unit,
             dark ? RGB(232, 238, 232) : RGB(255, 255, 255), RGB(246, 228, 196));
    DrawLily(hdc, width_ - s(40), s(122), 24.0 * unit, RGB(248, 188, 200), RGB(252, 224, 230));

    // Bangla letters falling like leaves through the hero (reference
    // welcome background). Deterministic positions from animPhase_;
    // with reduced motion animPhase_ never advances, so they rest.
    {
      static constexpr const wchar_t *kFalling[] = {L"অ", L"আ", L"ক", L"খ", L"গ", L"চ",
                                                    L"ট", L"ত", L"ন", L"প", L"ম", L"স"};
      SelectObject(hdc, fontBody_);
      for (int i = 0; i < 12; ++i) {
        const int fall = (animPhase_ * (1 + i % 3) + i * 53) % 220;
        const int lx = s(24 + (i * 137) % 600) +
                       static_cast<int>(s(6) * std::sin((animPhase_ + i * 20) / 9.0));
        const int ly = s(fall) - s(24);
        if (ly < 0 || ly > heroH - s(20)) {
          continue;
        }
        SetTextColor(hdc, (i % 3 == 0) ? RGB(238, 170, 178)
                                       : (dark ? RGB(96, 150, 112) : RGB(150, 205, 168)));
        RECT letterRc{.left = lx, .top = ly, .right = lx + s(28), .bottom = ly + s(28)};
        DrawTextW(hdc, kFalling[i], -1, &letterRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
      }
    }

    // Split logo: green left half, red right half, white দন্ত্য স.
    const int logoCx = s(88);
    const int logoCy = s(94);
    const int logoR = s(56);
    {
      HBRUSH shadow = CreateSolidBrush(dark ? RGB(4, 30, 20) : RGB(206, 228, 212));
      HGDIOBJ oldBrush = SelectObject(hdc, shadow);
      HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
      Ellipse(hdc, logoCx - logoR + s(3), logoCy - logoR + s(6), logoCx + logoR + s(3),
              logoCy + logoR + s(6));
      HBRUSH green = CreateSolidBrush(RGB(0, 106, 78));
      SelectObject(hdc, green);
      Ellipse(hdc, logoCx - logoR, logoCy - logoR, logoCx + logoR, logoCy + logoR);
      const int saved = SaveDC(hdc);
      IntersectClipRect(hdc, logoCx, logoCy - logoR, logoCx + logoR, logoCy + logoR);
      HBRUSH red = CreateSolidBrush(RGB(198, 40, 40));
      SelectObject(hdc, red);
      Ellipse(hdc, logoCx - logoR, logoCy - logoR, logoCx + logoR, logoCy + logoR);
      RestoreDC(hdc, saved);
      SelectObject(hdc, oldPen);
      SelectObject(hdc, oldBrush);
      DeleteObject(red);
      DeleteObject(green);
      DeleteObject(shadow);
    }
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, fontSun_));
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT sunText{.left = logoCx - logoR,
                 .top = logoCy - s(46),
                 .right = logoCx + logoR,
                 .bottom = logoCy + s(46)};
    DrawTextW(hdc, L"স", -1, &sunText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Title, subtitle and the slogan in two colours, as the reference.
    SelectObject(hdc, fontTitle_);
    SetTextColor(hdc, dark ? RGB(110, 220, 150) : RGB(10, 122, 62));
    RECT titleRc{.left = s(162), .top = s(26), .right = width_ - s(190), .bottom = s(84)};
    DrawTextW(hdc, L"সুবর্ণ", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, fontSubtitle_);
    SetTextColor(hdc, pal.textPrimary);
    RECT subtitleRc{.left = s(164), .top = s(86), .right = width_ - s(190), .bottom = s(114)};
    DrawTextW(hdc, L"বাংলা কীবোর্ড", -1, &subtitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, fontSlogan_);
    SetTextColor(hdc, pal.textPrimary);
    RECT slogan1{.left = s(164), .top = s(120), .right = width_ - s(190), .bottom = s(144)};
    DrawTextW(hdc, L"ভাষা আমার অধিকার", -1, &slogan1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(hdc, dark ? RGB(110, 220, 150) : RGB(10, 122, 62));
    RECT slogan2{.left = s(164), .top = s(144), .right = width_ - s(190), .bottom = s(168)};
    DrawTextW(hdc, L"লেখা আমার শক্তি", -1, &slogan2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Close button over the hero.
    if (hoverId_ == kIdClose)
      draw::FillRoundRect(hdc, rcClose_, s(8), pal.surfaceHover, pal.surfaceHover, 0);
    RECT xr = rcClose_;
    InflateRect(&xr, -s(11), -s(11));
    draw::DrawCrossIcon(hdc, xr, hoverId_ == kIdClose ? pal.danger : pal.textSecondary);

    // Welcome line and version pill under the hero (reference body).
    SelectObject(hdc, fontBody_);
    SetTextColor(hdc, pal.textPrimary);
    RECT welcomeRc{.left = s(32), .top = s(208), .right = width_ - s(32), .bottom = s(234)};
    DrawTextW(hdc, L"সুবর্ণ বাংলা কীবোর্ডে স্বাগতম।", -1, &welcomeRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, fontSmall_);
    SetTextColor(hdc, pal.textSecondary);
    RECT descRc{.left = s(32), .top = s(234), .right = width_ - s(32), .bottom = s(258)};
    DrawTextW(hdc, L"সহজে, দ্রুত ও নির্ভুলভাবে বাংলায় লিখুন — যেকোনো অ্যাপে, যেকোনো সময়।", -1, &descRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT versionPill{.left = s(32), .top = s(262), .right = s(252), .bottom = s(288)};
    draw::FillRoundRect(hdc, versionPill, s(13), dark ? pal.surfaceBg : RGB(232, 246, 236),
                        pal.border, 1);
    SetTextColor(hdc, dark ? RGB(110, 220, 150) : RGB(10, 122, 62));
    const std::wstring versionText = std::wstring{L"সংস্করণ "} +
                                     std::wstring{suborno::version::kBanglaW} +
                                     L"  •  Windows 10 / 11";
    DrawTextW(hdc, versionText.c_str(), -1, &versionPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Layout pills.
    SelectObject(hdc, fontSmall_);
    SetTextColor(hdc, pal.textSecondary);
    RECT layoutLabel{.left = s(32), .top = s(292), .right = width_ - s(32), .bottom = s(316)};
    DrawTextW(hdc, L"কীবোর্ড লেআউট বেছে নিন", -1, &layoutLabel,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, fontBody_);
    for (int i = 0; i < 4; ++i) {
      const bool selected = kLayouts[i] == layout_;
      const COLORREF fill =
          selected ? pal.accent : (hoverId_ == kIdPillFirst + i ? pal.surfaceHover : pal.surfaceBg);
      draw::FillRoundRect(hdc, rcPills_[i], s(19), fill, selected ? pal.accent : pal.border, 1);
      SetTextColor(hdc, selected ? pal.accentText : pal.textPrimary);
      DrawTextW(hdc, kLayoutNames[i], -1, &rcPills_[i], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // Typing test box frame (native EDIT sits inside).
    SelectObject(hdc, fontSmall_);
    SetTextColor(hdc, pal.textSecondary);
    RECT editLabel{.left = s(32), .top = s(372), .right = width_ - s(32), .bottom = s(396)};
    DrawTextW(hdc, L"এখানে লিখে পরীক্ষা করুন", -1, &editLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw::FillRoundRect(hdc, rcEdit_, s(10), pal.cardBg,
                        focusId_ == kIdEdit ? pal.focusRing : pal.border,
                        focusId_ == kIdEdit ? 2 : 1);

    // Start / Later buttons.
    SelectObject(hdc, fontBody_);
    draw::FillRoundRect(hdc, rcLater_, s(22),
                        hoverId_ == kIdLater ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    SetTextColor(hdc, pal.textPrimary);
    DrawTextW(hdc, L"পরে করব", -1, &rcLater_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    draw::FillRoundRect(hdc, rcStart_, s(22), hoverId_ == kIdStart ? pal.brandGreen : pal.accent,
                        pal.accent, 0);
    SetTextColor(hdc, pal.accentText);
    RECT startText = rcStart_;
    startText.right -= s(26);
    DrawTextW(hdc, L"শুরু করুন", -1, &startText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    {
      const int ax = rcStart_.right - s(30);
      const int ay = (rcStart_.top + rcStart_.bottom) / 2;
      HPEN arrowPen = CreatePen(PS_SOLID, std::max(2, s(2)), pal.accentText);
      HGDIOBJ prevPen = SelectObject(hdc, arrowPen);
      MoveToEx(hdc, ax, ay, nullptr);
      LineTo(hdc, ax + s(14), ay);
      MoveToEx(hdc, ax + s(8), ay - s(6), nullptr);
      LineTo(hdc, ax + s(14), ay);
      LineTo(hdc, ax + s(8), ay + s(6));
      SelectObject(hdc, prevPen);
      DeleteObject(arrowPen);
    }

    // Keyboard focus ring.
    if (focusRingVisible_ && (GetFocus() == hwnd || GetFocus() == hwndEdit_)) {
      RECT ring{};
      if (focusId_ == kIdClose)
        ring = rcClose_;
      else if (focusId_ >= kIdPillFirst && focusId_ < kIdPillFirst + 4)
        ring = rcPills_[focusId_ - kIdPillFirst];
      else if (focusId_ == kIdEdit)
        ring = rcEdit_;
      else if (focusId_ == kIdStart)
        ring = rcStart_;
      else if (focusId_ == kIdLater)
        ring = rcLater_;
      if (!IsRectEmpty(&ring)) {
        InflateRect(&ring, s(3), s(3));
        HPEN pen = CreatePen(PS_SOLID, std::max(1, s(2)), pal.focusRing);
        HGDIOBJ prevPen = SelectObject(hdc, pen);
        HGDIOBJ prevBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        RoundRect(hdc, ring.left, ring.top, ring.right, ring.bottom, s(12), s(12));
        SelectObject(hdc, prevBrush);
        SelectObject(hdc, prevPen);
        DeleteObject(pen);
      }
    }
    SelectObject(hdc, oldFont);
  }
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK WelcomeWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  WelcomeWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<WelcomeWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<WelcomeWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<WelcomeWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      std::vector<AccessibilityElement> elements;
      auto add = [&elements, self](int id, const std::wstring &name, const RECT &bounds,
                                   CONTROLTYPEID type, bool invoke) {
        AccessibilityElement el;
        el.id = id;
        el.name = name;
        el.bounds = bounds;
        el.controlType = type;
        el.invoke = invoke;
        el.keyboardFocusable = true;
        el.hasKeyboardFocus = self->focusId_ == id;
        elements.push_back(el);
      };
      add(kIdClose, L"বন্ধ করুন", self->rcClose_, UIA_ButtonControlTypeId, true);
      for (int i = 0; i < 4; ++i) {
        add(kIdPillFirst + i, kLayoutNames[i], self->rcPills_[i], UIA_RadioButtonControlTypeId,
            true);
        elements.back().selectable = true;
        elements.back().isSelected = kLayouts[i] == self->layout_;
        elements.back().toggleable = true;
        elements.back().toggleState = elements.back().isSelected;
      }
      AccessibilityElement edit;
      edit.id = kIdEdit;
      edit.name = L"এখানে লিখে পরীক্ষা করুন";
      edit.controlType = UIA_EditControlTypeId;
      edit.invoke = false;
      edit.bounds = self->rcEdit_;
      edit.hwnd = self->hwndEdit_;
      edit.keyboardFocusable = true;
      edit.hasKeyboardFocus = self->focusId_ == kIdEdit;
      elements.push_back(edit);
      add(kIdStart, L"শুরু করুন", self->rcStart_, UIA_ButtonControlTypeId, true);
      add(kIdLater, L"পরে করব", self->rcLater_, UIA_ButtonControlTypeId, true);
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"সুবর্ণ — স্বাগতম", buildElements,
                                     result)) {
      return result;
    }
  }
  if (msg == kAccessibilitySetFocusMessage) {
    self->SetFocusId(static_cast<int>(wParam), true);
    return 0;
  }

  switch (msg) {
  case WM_PAINT:
    self->OnPaint(hwnd);
    return 0;
  case WM_TIMER:
    if (wParam == kAnimTimerId && IsWindowVisible(hwnd)) {
      self->animPhase_ = (self->animPhase_ + 1) % 100000;
      RECT hero{.left = 0,
                .top = 0,
                .right = self->width_,
                .bottom = draw::DpiScale(kHeroHeight, self->dpi_)};
      InvalidateRect(hwnd, &hero, FALSE);
    }
    return 0;
  case WM_KEYDOWN:
    if (self->OnKeyDown(wParam))
      return 0;
    break;
  case WM_MOUSEMOVE: {
    POINT pt{.x = GET_X_LPARAM(lParam), .y = GET_Y_LPARAM(lParam)};
    int hover = 0;
    if (PtInRect(&self->rcClose_, pt))
      hover = kIdClose;
    else if (PtInRect(&self->rcStart_, pt))
      hover = kIdStart;
    else if (PtInRect(&self->rcLater_, pt))
      hover = kIdLater;
    else {
      for (int i = 0; i < 4; ++i) {
        if (PtInRect(&self->rcPills_[i], pt))
          hover = kIdPillFirst + i;
      }
    }
    if (hover != self->hoverId_) {
      self->hoverId_ = hover;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    // Arm leave tracking like every other virtual-button window:
    // without it hover stayed painted after the mouse left.
    TRACKMOUSEEVENT tme{.cbSize = sizeof(TRACKMOUSEEVENT),
                        .dwFlags = TME_LEAVE,
                        .hwndTrack = hwnd,
                        .dwHoverTime = 0};
    TrackMouseEvent(&tme);
    return 0;
  }
  case WM_MOUSELEAVE:
    if (self->hoverId_ != 0) {
      self->hoverId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_CAPTURECHANGED:
    // Capture taken by another window: the button-up will never
    // arrive here, so hover must not stick. Our own ReleaseCapture
    // in WM_LBUTTONUP reports no new capture window (lParam null)
    // and the mouse is still over the button, so hover survives it.
    if (lParam != 0 && reinterpret_cast<HWND>(lParam) != hwnd && self->hoverId_ != 0) {
      self->hoverId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_CANCELMODE:
    if (self->hoverId_ != 0) {
      self->hoverId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN: {
    POINT pt{.x = GET_X_LPARAM(lParam), .y = GET_Y_LPARAM(lParam)};
    int hitId = 0;
    if (PtInRect(&self->rcClose_, pt)) {
      hitId = kIdClose;
    } else if (PtInRect(&self->rcStart_, pt)) {
      hitId = kIdStart;
    } else if (PtInRect(&self->rcLater_, pt)) {
      hitId = kIdLater;
    } else {
      for (int i = 0; i < 4; ++i) {
        if (PtInRect(&self->rcPills_[i], pt)) {
          hitId = kIdPillFirst + i;
          break;
        }
      }
    }
    if (hitId != 0) {
      if (hitId >= kIdPillFirst && hitId < kIdPillFirst + 5) {
        self->SetFocusId(hitId, false);
      }
      // Capture before activating (still on button-down, timing
      // unchanged) so the button-up reaches this window even when
      // released outside it. Close/Start/Later release capture
      // again inside Finish(), before the window hides.
      // SetCapture does not move keyboard focus.
      SetCapture(hwnd);
      self->Activate(hitId);
    }
    return 0;
  }
  case WM_LBUTTONUP:
    // No pressed state to snapshot; just end the press capture.
    // ReleaseCapture re-enters WM_CAPTURECHANGED with lParam null,
    // which deliberately keeps hover (mouse still over the button).
    if (GetCapture() == hwnd) {
      ReleaseCapture();
    }
    return 0;
  case WM_CTLCOLOREDIT: {
    const auto &pal = suborno::tsf::GetThemePalette(self->theme_);
    HDC hdc = reinterpret_cast<HDC>(wParam);
    SetBkColor(hdc, pal.cardBg);
    SetTextColor(hdc, pal.textPrimary);
    static HBRUSH brush = nullptr;
    if (brush)
      DeleteObject(brush);
    brush = CreateSolidBrush(pal.cardBg);
    return reinterpret_cast<LRESULT>(brush);
  }
  case WM_DPICHANGED: {
    // No early return on unchanged DPI: the suggested rect still has
    // to be applied (fitted into the new monitor's work area, not raw
    // suggested position + own size), and dpi_ may hold a capped value
    // a larger monitor now allows in full.
    const UINT newDpi = HIWORD(wParam);
    const auto *suggested = reinterpret_cast<const RECT *>(lParam);
    RECT current{};
    GetWindowRect(hwnd, &current);
    const RECT wa = draw::MonitorWorkAreaForRect((suggested != nullptr) ? *suggested : current);
    self->dpi_ = draw::FitDpiForLogicalSize((newDpi != 0) ? newDpi : self->dpi_, kBaseWidth,
                                            kBaseHeight, wa);
    self->RebuildFonts();
    self->LayoutControls();
    const RECT rc = draw::DpiChangedWindowRect(hwnd, suggested, self->width_, self->height_);
    self->width_ = rc.right - rc.left;
    self->height_ = rc.bottom - rc.top;
    SetWindowPos(hwnd, nullptr, rc.left, rc.top, self->width_, self->height_,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd, draw::DpiScale(14, self->dpi_));
    InvalidateRect(hwnd, nullptr, TRUE);
    return 0;
  }
  case WM_DISPLAYCHANGE: {
    // Monitor unplugged/resolution changed while visible: a window
    // left lost or clipped outside every work area is refit through
    // the same path as a DPI change (effective DPI re-capped, layout
    // rescaled, rect fitted into the nearest work area); a
    // still-visible position, including a multi-monitor straddle, is
    // left exactly as placed. Press capture/hover state is reset by
    // WM_CAPTURECHANGED/WM_CANCELMODE/WM_MOUSELEAVE, not here.
    RECT current{};
    if (GetWindowRect(hwnd, &current) && !draw::RectMostlyVisibleOnWorkAreas(current)) {
      return WndProc(hwnd, WM_DPICHANGED, MAKELPARAM(0, GetDpiForWindow(hwnd)),
                     reinterpret_cast<LPARAM>(&current));
    }
    return 0;
  }
  case WM_CLOSE:
    self->Finish();
    return 0;
  case WM_DESTROY:
    KillTimer(hwnd, kAnimTimerId);
    return 0;
  default:
    break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace suborno::app
