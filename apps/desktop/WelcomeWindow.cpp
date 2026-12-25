// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "WelcomeWindow.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "AccessibilityProvider.h"
#include "AppController.h"
#include "Theme.h"
#include "ThemeDraw.h"

namespace suborno::app {

namespace {
constexpr wchar_t kWelcomeClassName[] = L"SubornoWelcomeWindow";
constexpr UINT_PTR kAnimTimerId = 1;
constexpr int kBaseWidth = 660;
constexpr int kBaseHeight = 560;
constexpr int kHeroHeight = 196;

// Control ids: 1 close, 10..14 layout pills, 20 typing edit, 30 start,
// 31 later. Tab order: Start, Later, layout pills, typing edit, Close.
constexpr int kIdClose = 1;
constexpr int kIdPillFirst = 10;
constexpr int kIdEdit = 20;
constexpr int kIdStart = 30;
constexpr int kIdLater = 31;

constexpr suborno::engine::LayoutId kLayouts[5] = {
    suborno::engine::LayoutId::BornoPhonetic, suborno::engine::LayoutId::AvroPhonetic,
    suborno::engine::LayoutId::Khipro, suborno::engine::LayoutId::National,
    suborno::engine::LayoutId::Probhat};
constexpr const wchar_t *kLayoutNames[5] = {L"Borno", L"Avro", L"Khipro", L"National", L"Probhat"};

constexpr COLORREF kMagenta = RGB(226, 19, 110);
constexpr COLORREF kSunRed = RGB(200, 16, 46);
constexpr COLORREF kHeroGreen = RGB(6, 43, 28);
constexpr COLORREF kHeroGreenLight = RGB(10, 61, 40);
constexpr COLORREF kGold = RGB(232, 181, 77);
constexpr COLORREF kCream = RGB(255, 248, 236);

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

// The typing edit is a real native control so TSF composition works in it.
// Tab/Shift+Tab leave the edit into the window's virtual focus order and
// Escape defers the welcome, matching the other surfaces (BUG-008).
LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR /*subclassId*/, DWORD_PTR refData) {
  auto *self = reinterpret_cast<WelcomeWindow *>(refData);
  if (msg == WM_NCDESTROY) {
    RemoveWindowSubclass(hwnd, EditSubclassProc, 1);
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
  HFONT *fonts[] = {&fontTitle_, &fontSlogan_, &fontBody_, &fontSmall_, &fontSun_, &fontEdit_};
  for (HFONT *font : fonts) {
    if (*font) {
      DeleteObject(*font);
      *font = nullptr;
    }
  }
  fontTitle_ = draw::CreateUiFont(dpi_, 20, FW_BOLD, L"Nirmala UI");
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
  const int pillW = (width_ - s(64) - pillGap * 4) / 5;
  for (int i = 0; i < 5; ++i) {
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
    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0)
      dpi_ = 96;
    RebuildFonts();

    hwndEdit_ =
        CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0,
                        10, 10, hwnd_, nullptr, hInst_, nullptr);
    if (hwndEdit_) {
      SetWindowSubclass(hwndEdit_, EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
      SendMessageW(hwndEdit_, EM_SETCUEBANNER, TRUE,
                   reinterpret_cast<LPARAM>(L"আমার সোনার বাংলা আমি তোমায় ভালোবাসি"));
    }
  }

  LayoutControls();
  RECT wa{.left = 0,
          .top = 0,
          .right = GetSystemMetrics(SM_CXSCREEN),
          .bottom = GetSystemMetrics(SM_CYSCREEN)};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  const int x = wa.left + ((wa.right - wa.left - width_) / 2);
  const int y = wa.top + ((wa.bottom - wa.top - height_) / 2);
  SetWindowPos(hwnd_, nullptr, x, y, width_, height_, SWP_NOZORDER);
  draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(14, dpi_));

  focusId_ = kIdStart;
  focusRingVisible_ = true;
  hoverId_ = 0;
  ShowWindow(hwnd_, SW_SHOWNORMAL);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
  SetTimer(hwnd_, kAnimTimerId, 50, nullptr);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void WelcomeWindow::Finish() {
  if (hwnd_) {
    KillTimer(hwnd_, kAnimTimerId);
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
  if (index < 0 || index >= 5)
    return;
  layout_ = kLayouts[index];
  if (notifyController && controller_) {
    controller_->SetLayoutAndStyle(layout_, style_);
  }
  if (hwnd_)
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void WelcomeWindow::Activate(int id) {
  if (id >= kIdPillFirst && id < kIdPillFirst + 5) {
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
    for (int i = 0; i < 5; ++i) {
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
  const int order[] = {kIdStart,         kIdLater,         kIdPillFirst,
                       kIdPillFirst + 1, kIdPillFirst + 2, kIdPillFirst + 3,
                       kIdPillFirst + 4, kIdEdit,          kIdClose};
  constexpr int kOrderCount = 9;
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
  if (focusId_ >= kIdPillFirst && focusId_ < kIdPillFirst + 5 &&
      (key == VK_LEFT || key == VK_RIGHT)) {
    int index = focusId_ - kIdPillFirst + (key == VK_RIGHT ? 1 : 4);
    index %= 5;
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

void WelcomeWindow::Destroy() {
  if (hwnd_) {
    KillTimer(hwnd_, kAnimTimerId);
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    hwndEdit_ = nullptr;
  }
  HFONT *fonts[] = {&fontTitle_, &fontSlogan_, &fontBody_, &fontSmall_, &fontSun_, &fontEdit_};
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

    // Hero: deep green field matching resources/welcome/suborno-welcome.svg.
    const int heroH = s(kHeroHeight);
    constexpr int kBands = 32;
    for (int i = 0; i < kBands; ++i) {
      RECT band{.left = 0,
                .top = heroH * i / kBands,
                .right = width_,
                .bottom = heroH * (i + 1) / kBands + 1};
      FillRectColor(hdc, band, LerpColor(kHeroGreen, kHeroGreenLight, i / double(kBands - 1)));
    }

    // Animated petals drifting up through the hero.
    for (int i = 0; i < 14; ++i) {
      const int px = s(40 + (i * 173) % 580);
      const int py = heroH - s((animPhase_ * 2 + i * 37) % 190);
      const int r = s(3 + (i % 3));
      HBRUSH petal = CreateSolidBrush(RGB(27, 92, 62));
      HGDIOBJ oldBrush = SelectObject(hdc, petal);
      HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
      Ellipse(hdc, px - r, py - r, px + r, py + r);
      SelectObject(hdc, oldPen);
      SelectObject(hdc, oldBrush);
      DeleteObject(petal);
    }

    // Red sun with a soft pulsing ring and the origami স.
    const int sunCx = width_ - s(128);
    const int sunCy = s(88);
    const int sunR = s(60);
    const int pulse = s(4) + static_cast<int>(s(3) * (0.5 + 0.5 * std::sin(animPhase_ / 6.0)));
    HPEN ringPen = CreatePen(PS_SOLID, std::max(1, s(2)), RGB(120, 30, 45));
    HGDIOBJ oldPen = SelectObject(hdc, ringPen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Ellipse(hdc, sunCx - sunR - pulse, sunCy - sunR - pulse, sunCx + sunR + pulse,
            sunCy + sunR + pulse);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(ringPen);

    HBRUSH sunBrush = CreateSolidBrush(kSunRed);
    oldBrush = SelectObject(hdc, sunBrush);
    oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    Ellipse(hdc, sunCx - sunR, sunCy - sunR, sunCx + sunR, sunCy + sunR);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(sunBrush);

    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, fontSun_));
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT sunText{
        .left = sunCx - sunR, .top = sunCy - s(46), .right = sunCx + sunR, .bottom = sunCy + s(46)};
    DrawTextW(hdc, L"স", -1, &sunText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    // Origami facet cuts across the glyph.
    HPEN facetPen = CreatePen(PS_SOLID, std::max(1, s(2)), kSunRed);
    oldPen = SelectObject(hdc, facetPen);
    MoveToEx(hdc, sunCx - s(44), sunCy - s(30), nullptr);
    LineTo(hdc, sunCx + s(30), sunCy + s(38));
    MoveToEx(hdc, sunCx + s(46), sunCy - s(34), nullptr);
    LineTo(hdc, sunCx - s(24), sunCy + s(42));
    MoveToEx(hdc, sunCx - s(48), sunCy + s(6), nullptr);
    LineTo(hdc, sunCx + s(48), sunCy - s(12));
    SelectObject(hdc, oldPen);
    DeleteObject(facetPen);

    // Shaheed Minar pillars at the hero's base.
    HBRUSH pillarBrush = CreateSolidBrush(kCream);
    oldBrush = SelectObject(hdc, pillarBrush);
    oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    const double heights[5] = {0.52, 0.78, 1.0, 0.78, 0.52};
    for (int i = 0; i < 5; ++i) {
      const int cx = sunCx + s((i - 2) * 34);
      const int h = static_cast<int>(s(92) * heights[i]);
      const int w = s(9);
      POINT pts[4] = {{.x = cx - w, .y = heroH},
                      {.x = cx - w / 2 + s(3), .y = heroH - h},
                      {.x = cx + w / 2 + s(3), .y = heroH - h},
                      {.x = cx + w, .y = heroH}};
      Polygon(hdc, pts, 4);
    }
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pillarBrush);

    // Green hill strip along the hero base.
    HBRUSH hillBrush = CreateSolidBrush(kHeroGreen);
    oldBrush = SelectObject(hdc, hillBrush);
    oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    POINT hill[9];
    for (int i = 0; i < 7; ++i) {
      const int x = width_ * i / 6;
      const int y = heroH - s(10) - static_cast<int>(s(8) * std::sin(i * 1.1));
      hill[i] = {.x = x, .y = y};
    }
    hill[7] = {.x = width_, .y = heroH};
    hill[8] = {.x = 0, .y = heroH};
    Polygon(hdc, hill, 9);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(hillBrush);

    // Brand badge: only "সুবর্ণ".
    SelectObject(hdc, fontBody_);
    RECT dash{.left = s(24), .top = s(35), .right = s(52), .bottom = s(40)};
    FillRectColor(hdc, dash, kGold);
    RECT badge{.left = s(60), .top = s(20), .right = s(154), .bottom = s(54)};
    SetTextColor(hdc, kCream);
    DrawTextW(hdc, L"সুবর্ণ", -1, &badge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Close button over the hero.
    if (hoverId_ == kIdClose)
      draw::FillRoundRect(hdc, rcClose_, s(8), RGB(255, 227, 239), RGB(255, 227, 239), 0);
    RECT xr = rcClose_;
    InflateRect(&xr, -s(11), -s(11));
    draw::DrawCrossIcon(hdc, xr, hoverId_ == kIdClose ? kMagenta : kCream);

    // Title and slogan.
    SelectObject(hdc, fontTitle_);
    SetTextColor(hdc, pal.textPrimary);
    RECT titleRc{.left = s(32), .top = s(212), .right = width_ - s(32), .bottom = s(252)};
    DrawTextW(hdc, L"সুবর্ণতে স্বাগতম", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, fontSlogan_);
    SetTextColor(hdc, kMagenta);
    RECT sloganRc{.left = s(32), .top = s(252), .right = width_ - s(32), .bottom = s(284)};
    DrawTextW(hdc, L"ভাষা আমার অধিকার, লেখা আমার শক্তি", -1, &sloganRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Layout pills.
    SelectObject(hdc, fontSmall_);
    SetTextColor(hdc, pal.textSecondary);
    RECT layoutLabel{.left = s(32), .top = s(292), .right = width_ - s(32), .bottom = s(316)};
    DrawTextW(hdc, L"কীবোর্ড লেআউট বেছে নিন", -1, &layoutLabel,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, fontBody_);
    for (int i = 0; i < 5; ++i) {
      const bool selected = kLayouts[i] == layout_;
      const COLORREF fill =
          selected ? kMagenta : (hoverId_ == kIdPillFirst + i ? pal.surfaceHover : pal.surfaceBg);
      draw::FillRoundRect(hdc, rcPills_[i], s(19), fill, selected ? kMagenta : pal.border, 1);
      SetTextColor(hdc, selected ? RGB(255, 255, 255) : pal.textPrimary);
      DrawTextW(hdc, kLayoutNames[i], -1, &rcPills_[i], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // Typing test box frame (native EDIT sits inside).
    SelectObject(hdc, fontSmall_);
    SetTextColor(hdc, pal.textSecondary);
    RECT editLabel{.left = s(32), .top = s(372), .right = width_ - s(32), .bottom = s(396)};
    DrawTextW(hdc, L"এখানে লিখে পরীক্ষা করুন", -1, &editLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw::FillRoundRect(hdc, rcEdit_, s(10), pal.cardBg,
                        focusId_ == kIdEdit ? kMagenta : pal.border, focusId_ == kIdEdit ? 2 : 1);

    // Start / Later buttons.
    SelectObject(hdc, fontBody_);
    draw::FillRoundRect(hdc, rcLater_, s(10),
                        hoverId_ == kIdLater ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    SetTextColor(hdc, pal.textPrimary);
    DrawTextW(hdc, L"পরে করব", -1, &rcLater_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    draw::FillRoundRect(hdc, rcStart_, s(10), hoverId_ == kIdStart ? RGB(198, 14, 96) : kMagenta,
                        kMagenta, 0);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawTextW(hdc, L"শুরু করুন", -1, &rcStart_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Keyboard focus ring.
    if (focusRingVisible_ && (GetFocus() == hwnd || GetFocus() == hwndEdit_)) {
      RECT ring{};
      if (focusId_ == kIdClose)
        ring = rcClose_;
      else if (focusId_ >= kIdPillFirst && focusId_ < kIdPillFirst + 5)
        ring = rcPills_[focusId_ - kIdPillFirst];
      else if (focusId_ == kIdEdit)
        ring = rcEdit_;
      else if (focusId_ == kIdStart)
        ring = rcStart_;
      else if (focusId_ == kIdLater)
        ring = rcLater_;
      if (!IsRectEmpty(&ring)) {
        InflateRect(&ring, s(3), s(3));
        HPEN pen = CreatePen(PS_SOLID, std::max(1, s(2)), kMagenta);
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
      for (int i = 0; i < 5; ++i) {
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
      for (int i = 0; i < 5; ++i) {
        if (PtInRect(&self->rcPills_[i], pt))
          hover = kIdPillFirst + i;
      }
    }
    if (hover != self->hoverId_) {
      self->hoverId_ = hover;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  }
  case WM_LBUTTONDOWN: {
    POINT pt{.x = GET_X_LPARAM(lParam), .y = GET_Y_LPARAM(lParam)};
    if (PtInRect(&self->rcClose_, pt)) {
      self->Activate(kIdClose);
    } else if (PtInRect(&self->rcStart_, pt)) {
      self->Activate(kIdStart);
    } else if (PtInRect(&self->rcLater_, pt)) {
      self->Activate(kIdLater);
    } else {
      for (int i = 0; i < 5; ++i) {
        if (PtInRect(&self->rcPills_[i], pt)) {
          self->SetFocusId(kIdPillFirst + i, false);
          self->Activate(kIdPillFirst + i);
        }
      }
    }
    return 0;
  }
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
    const UINT newDpi = HIWORD(wParam);
    if (newDpi != 0 && newDpi != self->dpi_) {
      self->dpi_ = newDpi;
      self->RebuildFonts();
      self->LayoutControls();
      draw::ApplyRoundedWindowRegion(hwnd, draw::DpiScale(14, self->dpi_));
    }
    const auto *suggested = reinterpret_cast<const RECT *>(lParam);
    if (suggested) {
      SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, self->width_, self->height_,
                   SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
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
