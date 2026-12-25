// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "TopbarWindow.h"
#include "../../src/core/common/UpdateInfo.h"
#include "AccessibilityProvider.h"
#include "Theme.h"
#include "ThemeDraw.h"
#include "ThemedMenu.h"
#include "tsf/SettingsStore.h"

#include <algorithm>
#include <vector>

namespace suborno::app {

namespace {

constexpr wchar_t kTopbarClassName[] = L"SubornoFloatingTopbar";
constexpr UINT_PTR kIdleTimerId = 401;

enum TopbarMenuCmd : UINT {
  CMD_LAYOUT_BORNO = 5001,
  CMD_LAYOUT_AVRO,
  CMD_LAYOUT_KHIPRO,
  CMD_LAYOUT_NAT_NORMAL,
  CMD_LAYOUT_NAT_TRAD,
  CMD_LAYOUT_PROB_NORMAL,
  CMD_LAYOUT_PROB_TRAD,
  CMD_ENGLISH,
  CMD_LAYOUT_EDITOR,

  CMD_TOOLS_SETTINGS = 5101,
  CMD_TOOLS_OSK,
  CMD_THEME_BASE = 5120, // + ThemeId value (Light/Dark/Green only)
  CMD_SUGG_SHOW = 5140,
  CMD_SUGG_NEXT_WORD,
  CMD_LEARN_CLEAR_WORDS,
  CMD_LEARN_CLEAR_CHOICES,
  CMD_TOOLS_DOCS,
  CMD_TOOLS_LICENSE,
  CMD_TOOLS_ABOUT,

  CMD_CLOSE_TRAY = 5201,
  CMD_CLOSE_EXIT,
};

// Only these settings change what the Top Bar itself draws. Comparing
// them lets BroadcastRefreshToWindows skip a second synchronous repaint
// when the caller already showed and painted the bar before doing the
// slower registry/broadcast work (the double-click-open path).
bool SameTopbarVisualState(const suborno::engine::SettingsState &a,
                           const suborno::engine::SettingsState &b) noexcept {
  return a.theme == b.theme && a.imeEnabled == b.imeEnabled && a.currentLayout == b.currentLayout &&
         a.topbarVisible == b.topbarVisible && a.enableIdleDimming == b.enableIdleDimming &&
         a.idleOpacityPercent == b.idleOpacityPercent && a.idleTimeSeconds == b.idleTimeSeconds;
}

} // namespace

TopbarWindow::TopbarWindow(HINSTANCE hInst, IAppController *controller)
    : hInst_(hInst), controller_(controller) {}

TopbarWindow::~TopbarWindow() {
  Destroy();
}

bool TopbarWindow::Create() {
  if (hwnd_)
    return true;

  // Load first: WM_ERASEBKGND can arrive as soon as the window exists,
  // and it paints the selected theme's windowBg. A hardcoded dark class
  // brush would black-flash the Light theme,
  // and the old brush was also leaked (never saved or deleted) while
  // WM_ERASEBKGND returned 1 without painting, so DefWindowProc never
  // used that brush anyway. No class brush + theme-aware erase is the
  // documented contract: hbrBackground NULL means the application
  // erases the background itself.
  settings_ = suborno::tsf::SettingsStore::Load();

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(WNDCLASSEXW);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
  wc.lpfnWndProc = TopbarWindow::WndProc;
  wc.hInstance = hInst_;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kTopbarClassName;
  if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    return false;
  }

  hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                          kTopbarClassName, L"Suborno Topbar", WS_POPUP, 0, 0, width_, height_,
                          nullptr, nullptr, hInst_, this);
  if (!hwnd_)
    return false;

  dpi_ = GetDpiForWindow(hwnd_);
  if (dpi_ == 0)
    dpi_ = 96;
  font_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Nirmala UI");
  RecalcLayout();

  // Position top-center or restore saved position
  RECT wa{.left = 0,
          .top = 0,
          .right = GetSystemMetrics(SM_CXSCREEN),
          .bottom = GetSystemMetrics(SM_CYSCREEN)};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  int x = wa.left + ((wa.right - wa.left - width_) / 2);
  int y = wa.top + draw::DpiScale(6, dpi_);
  // -1/-1 is the "no remembered position" sentinel; any other value,
  // including negative coordinates on a left/above-primary monitor, is
  // a real saved position. The fit below pulls a position saved on a
  // since-disconnected monitor back into a live work area.
  if (settings_.rememberTopbarPosition && !(settings_.topbarX == -1 && settings_.topbarY == -1)) {
    x = settings_.topbarX;
    y = settings_.topbarY;
  }
  RECT rc{.left = x, .top = y, .right = x + width_, .bottom = y + height_};
  draw::FitRectToMonitorWorkArea(rc);
  width_ = rc.right - rc.left;
  height_ = rc.bottom - rc.top;
  SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
  draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(suborno::tsf::design::kRadiusLg, dpi_));

  SetOpacityPercent(100);
  lastActivityTick_ = GetTickCount64();
  SetTimer(hwnd_, kIdleTimerId, 250, nullptr);

  if (settings_.topbarVisible) {
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    // Paint synchronously before returning: the caller still has heavy
    // startup work (indicator, TSF activation) on this UI thread before
    // the message loop runs, and an unpainted layered window shows as a
    // blank white rectangle until then (real-PC video: ~2 s white bar
    // on double-click open).
    PaintNow();
  }
  return true;
}

void TopbarWindow::Destroy() {
  tooltip_.Destroy();
  if (hwnd_) {
    KillTimer(hwnd_, kIdleTimerId);
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (font_) {
    DeleteObject(font_);
    font_ = nullptr;
  }
}

void TopbarWindow::PaintNow() {
  if (!hwnd_ || !IsWindowVisible(hwnd_)) {
    return;
  }
  // Explicit invalidation is required: UpdateWindow only sends WM_PAINT
  // synchronously when the update region is non-empty. bErase=TRUE makes
  // BeginPaint send WM_ERASEBKGND first, which fills the theme
  // background, so even a failed or delayed full paint can never leave
  // the default white surface on screen.
  InvalidateRect(hwnd_, nullptr, TRUE);
  UpdateWindow(hwnd_);
}

void TopbarWindow::Show(bool visible) {
  if (!hwnd_ && !Create())
    return;
  ShowWindow(hwnd_, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
  if (visible) {
    ResetIdleTimer();
    PaintNow();
  }
}

bool TopbarWindow::IsVisible() const noexcept {
  return hwnd_ && IsWindowVisible(hwnd_);
}

void TopbarWindow::UpdateFromSettings(const suborno::engine::SettingsState &st) {
  const bool visualStateChanged = !SameTopbarVisualState(settings_, st);
  settings_ = st;
  if (!hwnd_) {
    return;
  }
  if (!settings_.enableIdleDimming) {
    SetOpacityPercent(100);
  }
  if (!visualStateChanged && IsVisible() == settings_.topbarVisible) {
    // Already showing exactly this state (double-click path paints
    // first, then PersistAndSync broadcasts the same settings back).
    return;
  }
  // Show() paints synchronously; the old trailing InvalidateRect left
  // the new theme/layout queued behind whatever the UI thread did next.
  Show(settings_.topbarVisible);
}

void TopbarWindow::RecalcLayout() {
  // Compact pill, no empty space: logo + layout label + gear + close.
  const int h = draw::DpiScale(suborno::tsf::design::kTopbarHeight, dpi_);
  const int z0W = draw::DpiScale(38, dpi_);
  const int z1W = draw::DpiScale(82, dpi_);
  const int z2W = draw::DpiScale(38, dpi_);
  const int z3W = draw::DpiScale(38, dpi_);
  width_ = z0W + z1W + z2W + z3W;
  height_ = h;

  const int inset = draw::DpiScale(2, dpi_);
  zoneRects_[0] = {.left = inset, .top = inset, .right = z0W, .bottom = h - inset};
  zoneRects_[1] = {.left = z0W, .top = inset, .right = z0W + z1W, .bottom = h - inset};
  zoneRects_[2] = {.left = z0W + z1W, .top = inset, .right = z0W + z1W + z2W, .bottom = h - inset};
  zoneRects_[3] = {
      .left = z0W + z1W + z2W, .top = inset, .right = width_ - inset, .bottom = h - inset};
  RefreshTooltips();
}

void TopbarWindow::RefreshTooltips() {
  if (!hwnd_) {
    return;
  }
  static const wchar_t *const kTexts[4] = {
      L"বাংলা / English — IME চালু বা বন্ধ করুন",
      L"Layout — কীবোর্ড layout বেছে নিন",
      L"Tools — Settings, On-Screen Keyboard ও Theme",
      L"Close — Tray-তে যান বা Suborno বন্ধ করুন",
  };
  tooltip_.SetTools(hwnd_, hInst_, zoneRects_, kTexts, 4);
}

void TopbarWindow::OnDpiChanged(UINT newDpi, const RECT *suggested) {
  // Apply the suggested rect even when the DPI value is unchanged:
  // resizing in place (SWP_NOMOVE) left the bar straddling the old
  // monitor edge or outside the new work area after a monitor move.
  if (newDpi != 0)
    dpi_ = newDpi;
  if (font_)
    DeleteObject(font_);
  font_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Nirmala UI");
  RecalcLayout();
  const RECT rc = draw::DpiChangedWindowRect(hwnd_, suggested, width_, height_);
  width_ = rc.right - rc.left;
  height_ = rc.bottom - rc.top;
  SetWindowPos(hwnd_, HWND_TOPMOST, rc.left, rc.top, width_, height_, SWP_NOACTIVATE);
  draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(suborno::tsf::design::kRadiusLg, dpi_));
  // A resize can expose unpainted pixels; repaint now, not whenever the
  // low-priority WM_PAINT eventually runs.
  PaintNow();
}

TopbarWindow::Zone TopbarWindow::HitTest(POINT pt) const noexcept {
  for (int i = 0; i < 4; ++i) {
    if (PtInRect(&zoneRects_[i], pt)) {
      return static_cast<Zone>(i);
    }
  }
  return Zone::None;
}

void TopbarWindow::SetOpacityPercent(int pct) {
  pct = std::clamp(pct, 10, 100);
  if (pct == currentOpacityPct_ || !hwnd_)
    return;
  currentOpacityPct_ = pct;
  const BYTE alpha = static_cast<BYTE>(MulDiv(pct, 255, 100));
  SetLayeredWindowAttributes(hwnd_, 0, alpha, LWA_ALPHA);
}

void TopbarWindow::ResetIdleTimer() {
  lastActivityTick_ = GetTickCount64();
  SetOpacityPercent(100);
}

void TopbarWindow::SaveDraggedPosition() {
  if (!hwnd_) {
    return;
  }
  RECT rc{};
  GetWindowRect(hwnd_, &rc);
  auto st = suborno::tsf::SettingsStore::Load();
  if (st.rememberTopbarPosition) {
    st.topbarX = rc.left;
    st.topbarY = rc.top;
    suborno::tsf::SettingsStore::Save(st);
  }
}

void TopbarWindow::CancelDrag() {
  if (!dragging_ && !movedDuringDrag_ && downZone_ == Zone::None) {
    return;
  }
  // The bar already sits at the dragged (clamped) position; only the
  // persisted copy lagged behind, so a restart jumped it back.
  if (movedDuringDrag_) {
    SaveDraggedPosition();
  }
  dragging_ = false;
  movedDuringDrag_ = false;
  downZone_ = Zone::None;
  if (hwnd_) {
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void TopbarWindow::OnTimer(UINT_PTR id) {
  if (id != kIdleTimerId || !hwnd_ || !IsWindowVisible(hwnd_))
    return;
  if (menuOpen_ || dragging_ || !settings_.enableIdleDimming) {
    SetOpacityPercent(100);
    return;
  }

  POINT pt{};
  GetCursorPos(&pt);
  RECT rc{};
  GetWindowRect(hwnd_, &rc);
  if (PtInRect(&rc, pt)) {
    ResetIdleTimer();
    return;
  }

  const ULONGLONG elapsedMs = GetTickCount64() - lastActivityTick_;
  if (elapsedMs >= static_cast<ULONGLONG>(settings_.idleTimeSeconds) * 1000ULL) {
    SetOpacityPercent(settings_.idleOpacityPercent);
  }
}

void TopbarWindow::HandleZoneClick(Zone z) {
  if (!controller_)
    return;
  const auto &pal = suborno::tsf::GetThemePalette(settings_.theme);

  if (z == Zone::Shield) {
    controller_->ToggleImeEnabled();
    return;
  }

  if (z == Zone::Layout) {
    using suborno::engine::LayoutId;
    using suborno::engine::TypingStyle;

    RECT r = zoneRects_[1];
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT *>(&r), 2);
    POINT anchor{.x = r.left, .y = r.bottom + draw::DpiScale(4, dpi_)};

    const bool isNat = (settings_.currentLayout == LayoutId::National);
    const bool isProb = (settings_.currentLayout == LayoutId::Probhat);
    const bool isTrad = (settings_.typingStyle == TypingStyle::Traditional);

    // Reference menu: brand header, keyboard icon per layout, green
    // tick on the selected row, an English row (global English), and
    // the Layout Editor. No Encoding row (screenshot audit
    // 2026-12-25: it was an extra row the reference does not have;
    // Unicode is the only encoding). A layout is only "selected"
    // while Bangla mode is on; in English mode the English row is.
    const bool banglaOn = settings_.imeEnabled;
    std::vector<ThemedMenuItem> items{
        ThemedMenuItem::Header(L"Suborno"),
        ThemedMenuItem::Action(CMD_LAYOUT_AVRO, L"Avro", false,
                               banglaOn && settings_.currentLayout == LayoutId::AvroPhonetic,
                               ThemedMenuIcon::Keyboard),
        ThemedMenuItem::Action(CMD_LAYOUT_KHIPRO, L"Khipro", false,
                               banglaOn && settings_.currentLayout == LayoutId::Khipro,
                               ThemedMenuIcon::Keyboard),
        ThemedMenuItem::Submenu(L"National",
                                {
                                    ThemedMenuItem::Action(CMD_LAYOUT_NAT_NORMAL, L"Normal", false,
                                                           banglaOn && isNat && !isTrad),
                                    ThemedMenuItem::Action(CMD_LAYOUT_NAT_TRAD, L"Traditional",
                                                           false, banglaOn && isNat && isTrad),
                                },
                                ThemedMenuIcon::Keyboard),
        ThemedMenuItem::Submenu(L"Probhat",
                                {
                                    ThemedMenuItem::Action(CMD_LAYOUT_PROB_NORMAL, L"Normal", false,
                                                           banglaOn && isProb && !isTrad),
                                    ThemedMenuItem::Action(CMD_LAYOUT_PROB_TRAD, L"Traditional",
                                                           false, banglaOn && isProb && isTrad),
                                },
                                ThemedMenuIcon::Keyboard),
        ThemedMenuItem::Action(CMD_ENGLISH, L"English", false, !banglaOn, ThemedMenuIcon::English),
        ThemedMenuItem::Action(CMD_LAYOUT_EDITOR, L"Keyboard Layout Editor", false, false,
                               ThemedMenuIcon::Keyboard),
    };

    menuOpen_ = true;
    const UINT cmd =
        ThemedMenu::Track(hInst_, hwnd_, anchor, items, pal, false, draw::DpiScale(185, dpi_));
    menuOpen_ = false;
    ResetIdleTimer();

    switch (cmd) {
    case CMD_LAYOUT_AVRO:
      controller_->SetLayoutAndStyle(LayoutId::AvroPhonetic, TypingStyle::Normal);
      break;
    case CMD_LAYOUT_KHIPRO:
      controller_->SetLayoutAndStyle(LayoutId::Khipro, TypingStyle::Normal);
      break;
    case CMD_LAYOUT_NAT_NORMAL:
      controller_->SetLayoutAndStyle(LayoutId::National, TypingStyle::Normal);
      break;
    case CMD_LAYOUT_NAT_TRAD:
      controller_->SetLayoutAndStyle(LayoutId::National, TypingStyle::Traditional);
      break;
    case CMD_LAYOUT_PROB_NORMAL:
      controller_->SetLayoutAndStyle(LayoutId::Probhat, TypingStyle::Normal);
      break;
    case CMD_LAYOUT_PROB_TRAD:
      controller_->SetLayoutAndStyle(LayoutId::Probhat, TypingStyle::Traditional);
      break;
    case CMD_ENGLISH:
      // Global English: same toggle the logo zone uses, only when
      // Bangla is currently on (selecting English while already in
      // English must not toggle back to Bangla).
      if (settings_.imeEnabled) {
        controller_->ToggleImeEnabled();
      }
      break;
    case CMD_LAYOUT_EDITOR:
      controller_->ShowLayoutEditor();
      break;
    default:
      break;
    }
    return;
  }

  if (z == Zone::Wrench) {
    RECT r = zoneRects_[2];
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT *>(&r), 2);
    RECT barRc{};
    GetWindowRect(hwnd_, &barRc);
    // Right-align the flyout to the bar edge: anchoring at the gear
    // zone left pushed the wider menu well past the bar's right end.
    POINT anchor{.x = barRc.right - draw::DpiScale(195, dpi_),
                 .y = r.bottom + draw::DpiScale(4, dpi_)};

    std::vector<ThemedMenuItem> themeItems;
    for (const auto tid : suborno::engine::kUserFacingThemes) {
      themeItems.push_back(
          ThemedMenuItem::Action(static_cast<UINT>(CMD_THEME_BASE + static_cast<int>(tid)),
                                 draw::Utf8ToWide(suborno::engine::ThemeDisplayName(tid)), false,
                                 suborno::engine::MigrateTheme(settings_.theme) == tid));
    }

    std::vector<ThemedMenuItem> items{
        ThemedMenuItem::Action(CMD_TOOLS_SETTINGS, L"Settings..."),
        ThemedMenuItem::Action(CMD_TOOLS_OSK, L"On-Screen Keyboard"),
        ThemedMenuItem::Submenu(L"Quick Theme", std::move(themeItems)),
        ThemedMenuItem::Submenu(
            L"Suggestion Bar",
            {
                ThemedMenuItem::Toggle(CMD_SUGG_SHOW, L"Show Suggestion Bar",
                                       settings_.showCandidateWindow),
                ThemedMenuItem::Toggle(CMD_SUGG_NEXT_WORD, L"Next Word Prediction",
                                       settings_.nextWordPrediction),
            }),
        ThemedMenuItem::Submenu(
            L"Learning...",
            {
                ThemedMenuItem::Action(CMD_LEARN_CLEAR_WORDS, L"Clear Learnt Words"),
                ThemedMenuItem::Action(CMD_LEARN_CLEAR_CHOICES, L"Clear Candidate Choices"),
            }),
        ThemedMenuItem::Separator(),
        ThemedMenuItem::Action(CMD_TOOLS_DOCS, L"Documentation"),
        ThemedMenuItem::Action(CMD_TOOLS_LICENSE, L"License & Credits..."),
        ThemedMenuItem::Action(CMD_TOOLS_ABOUT, L"About Suborno..."),
    };

    menuOpen_ = true;
    const UINT cmd =
        ThemedMenu::Track(hInst_, hwnd_, anchor, items, pal, false, draw::DpiScale(195, dpi_));
    menuOpen_ = false;
    ResetIdleTimer();

    if (cmd >= CMD_THEME_BASE &&
        cmd <= CMD_THEME_BASE + static_cast<UINT>(suborno::engine::ThemeId::Green)) {
      const auto tid = static_cast<suborno::engine::ThemeId>(cmd - CMD_THEME_BASE);
      if (suborno::engine::IsUserFacingTheme(tid)) {
        controller_->SetTheme(tid);
        return;
      }
    }
    switch (cmd) {
    case CMD_TOOLS_SETTINGS:
      controller_->ShowSettings();
      break;
    case CMD_TOOLS_OSK:
      controller_->ShowOsk();
      break;
    case CMD_SUGG_SHOW:
      controller_->ToggleShowCandidateWindow();
      break;
    case CMD_SUGG_NEXT_WORD:
      controller_->ToggleNextWordPrediction();
      break;
    case CMD_LEARN_CLEAR_WORDS:
      controller_->ClearLearntWords();
      break;
    case CMD_LEARN_CLEAR_CHOICES:
      controller_->ClearCandidateChoices();
      break;
    case CMD_TOOLS_DOCS:
      controller_->OpenDocumentation();
      break;
    case CMD_TOOLS_LICENSE:
      controller_->ShowLicenseViewer();
      break;
    case CMD_TOOLS_ABOUT:
      controller_->ShowAbout();
      break;
    default:
      break;
    }
    return;
  }

  if (z == Zone::Close) {
    RECT r = zoneRects_[3];
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT *>(&r), 2);
    RECT barRc{};
    GetWindowRect(hwnd_, &barRc);
    POINT anchor{.x = barRc.right - draw::DpiScale(175, dpi_),
                 .y = r.bottom + draw::DpiScale(4, dpi_)};

    std::vector<ThemedMenuItem> items{
        ThemedMenuItem::Action(CMD_CLOSE_TRAY, L"Switch to Tray"),
        ThemedMenuItem::Action(CMD_CLOSE_EXIT, L"Exit Suborno"),
    };

    menuOpen_ = true;
    const UINT cmd =
        ThemedMenu::Track(hInst_, hwnd_, anchor, items, pal, false, draw::DpiScale(175, dpi_));
    menuOpen_ = false;
    ResetIdleTimer();

    if (cmd == CMD_CLOSE_TRAY) {
      controller_->SwitchToTray();
    } else if (cmd == CMD_CLOSE_EXIT) {
      controller_->ExitApp();
    }
  }
}

void TopbarWindow::SetFocusZone(Zone z, bool keyboard) {
  focusZone_ = z;
  focusRingVisible_ = keyboard;
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void TopbarWindow::MoveFocus(int direction) {
  const int index = (static_cast<int>(focusZone_) + direction + 4) % 4;
  SetFocusZone(static_cast<Zone>(index), true);
}

void TopbarWindow::RestorePreviousFocus() {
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

bool TopbarWindow::OnKeyDown(WPARAM key) {
  const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
  switch (key) {
  case VK_TAB:
    MoveFocus(shift ? -1 : 1);
    return true;
  case VK_LEFT:
  case VK_UP:
    MoveFocus(-1);
    return true;
  case VK_RIGHT:
  case VK_DOWN:
    MoveFocus(1);
    return true;
  case VK_HOME:
    SetFocusZone(Zone::Shield, true);
    return true;
  case VK_END:
    SetFocusZone(Zone::Close, true);
    return true;
  case VK_RETURN:
  case VK_SPACE:
    HandleZoneClick(focusZone_);
    return true;
  case VK_ESCAPE:
    RestorePreviousFocus();
    return true;
  default:
    return false;
  }
}

void TopbarWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC screenDc = BeginPaint(hwnd, &ps);
  RECT rc{};
  GetClientRect(hwnd, &rc);

  {
    draw::BufferedPaint bp(hwnd, screenDc, rc);
    HDC hdc = bp.Dc();
    const auto &pal = suborno::tsf::GetThemePalette(settings_.theme);

    // Fill the whole client area first: the off-screen bitmap starts
    // undefined, and FillRoundRect alone leaves the corner pixels to
    // whatever the bitmap contained. The window region clips the
    // corners, but no pixel inside the bar may ever be white/undefined.
    SetDCBrushColor(hdc, pal.windowBg);
    FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    draw::FillRoundRect(hdc, rc, draw::DpiScale(suborno::tsf::design::kRadiusLg, dpi_),
                        pal.windowBg, pal.border, 1);

    // Zone hover highlight; while the mouse button is held on a zone
    // (and the bar is not being dragged) the pressed zone uses the
    // stronger surfaceActive fill.
    const Zone pressedZone =
        (downZone_ != Zone::None && !movedDuringDrag_) ? downZone_ : Zone::None;
    if (pressedZone != Zone::None || hoverZone_ != Zone::None) {
      const Zone shown = pressedZone != Zone::None ? pressedZone : hoverZone_;
      const RECT &hr = zoneRects_[static_cast<int>(shown)];
      const int hoverInset = draw::DpiScale(2, dpi_);
      RECT inner{.left = hr.left + hoverInset,
                 .top = hr.top + hoverInset,
                 .right = hr.right - hoverInset,
                 .bottom = hr.bottom - hoverInset};
      const COLORREF bg = pressedZone != Zone::None ? pal.surfaceActive : pal.surfaceHover;
      draw::FillRoundRect(hdc, inner, draw::DpiScale(suborno::tsf::design::kRadiusMd, dpi_), bg, bg,
                          0);
    }

    // Keyboard focus ring (BUG-008): focusRing outline around the
    // focused zone, shown only for keyboard navigation while we hold
    // focus.
    if (focusRingVisible_ && GetFocus() == hwnd) {
      RECT ring = zoneRects_[static_cast<int>(focusZone_)];
      const int ringInset = std::max(1, draw::DpiScale(1, dpi_));
      InflateRect(&ring, -ringInset, -ringInset);
      HPEN pen = CreatePen(PS_SOLID, std::max(1, draw::DpiScale(2, dpi_)), pal.focusRing);
      HGDIOBJ oldPen = SelectObject(hdc, pen);
      HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
      const int ringRadius = draw::DpiScale(suborno::tsf::design::kRadiusMd, dpi_);
      RoundRect(hdc, ring.left, ring.top, ring.right, ring.bottom, ringRadius * 2, ringRadius * 2);
      SelectObject(hdc, oldBrush);
      SelectObject(hdc, oldPen);
      DeleteObject(pen);
    }

    // Zone 0: Suborno logo (red/green স circle, muted in English mode)
    RECT logoRc = zoneRects_[0];
    InflateRect(&logoRc, -draw::DpiScale(8, dpi_), -draw::DpiScale(7, dpi_));
    draw::DrawSubornoLogo(hdc, logoRc, settings_.imeEnabled, pal);

    // Zone 1: Mode or layout name. Mode off shows only "English"
    // (user decision 2026-12-24: no Bangla-off text in the Top Bar);
    // the red colour keeps the off state unmistakable.
    const std::wstring label =
        settings_.imeEnabled
            ? draw::Utf8ToWide(suborno::engine::LayoutShortName(settings_.currentLayout))
            : L"English";
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, settings_.imeEnabled ? pal.textPrimary : pal.danger);
    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, font_));
    DrawTextW(hdc, label.c_str(), -1, &zoneRects_[1],
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldF);

    // Zone 2: Settings gear
    RECT gearRc = zoneRects_[2];
    InflateRect(&gearRc, -draw::DpiScale(9, dpi_), -draw::DpiScale(9, dpi_));
    draw::DrawGearIcon(hdc, gearRc, pal.wrenchColor);
    // Small calm update badge on the gear: only when a newer version
    // is actually known, never as a scare tactic.
    if (controller_ && suborno::engine::IsUpdateAvailable(controller_->GetUpdateInfo())) {
      const int d = draw::DpiScale(9, dpi_);
      RECT badge{.left = zoneRects_[2].right - d - draw::DpiScale(3, dpi_),
                 .top = zoneRects_[2].top + draw::DpiScale(3, dpi_),
                 .right = zoneRects_[2].right - draw::DpiScale(3, dpi_),
                 .bottom = zoneRects_[2].top + draw::DpiScale(3, dpi_) + d};
      HBRUSH b = CreateSolidBrush(pal.brandRed);
      HPEN pen = CreatePen(PS_SOLID, 1, pal.windowBg);
      HGDIOBJ ob = SelectObject(hdc, b);
      HGDIOBJ op = SelectObject(hdc, pen);
      Ellipse(hdc, badge.left, badge.top, badge.right, badge.bottom);
      SelectObject(hdc, op);
      SelectObject(hdc, ob);
      DeleteObject(pen);
      DeleteObject(b);
    }

    // Zone 3: Close cross
    RECT crossRc = zoneRects_[3];
    InflateRect(&crossRc, -draw::DpiScale(9, dpi_), -draw::DpiScale(9, dpi_));
    draw::DrawCrossIcon(hdc, crossRc, pal.textSecondary);
  }

  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK TopbarWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  TopbarWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<TopbarWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<TopbarWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): the provider rebuilds this list
    // on every getter, so state never goes stale. The guard keeps a
    // provider that outlives the window from touching freed state.
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<TopbarWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      std::vector<AccessibilityElement> elements{
          {.id = 1,
           .name = L"Toggle Bangla input mode",
           .bounds = self->zoneRects_[0],
           .controlType = UIA_ButtonControlTypeId},
          {.id = 2,
           .name = L"Select keyboard layout",
           .bounds = self->zoneRects_[1],
           .controlType = UIA_ButtonControlTypeId},
          {.id = 3,
           .name = L"Open tools menu",
           .bounds = self->zoneRects_[2],
           .controlType = UIA_ButtonControlTypeId},
          {.id = 4,
           .name = L"Open exit menu",
           .bounds = self->zoneRects_[3],
           .controlType = UIA_ButtonControlTypeId},
      };
      for (auto &element : elements) {
        element.keyboardFocusable = true;
        element.hasKeyboardFocus = element.id - 1 == static_cast<int>(self->focusZone_);
      }
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"Suborno Topbar", buildElements,
                                     result)) {
      return result;
    }
  }

  switch (msg) {
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_ERASEBKGND: {
    // Actually erase, in the selected theme. Returning nonzero without
    // painting (the old code) tells Windows the background is done
    // while the surface stays default white until WM_PAINT runs --
    // exactly the white bar in the real-PC video. DC_BRUSH with
    // SetDCBrushColor needs no allocated brush, so nothing can leak.
    const HDC hdc = reinterpret_cast<HDC>(wParam);
    if (!hdc) {
      return 0;
    }
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const auto &pal = suborno::tsf::GetThemePalette(self->settings_.theme);
    SetDCBrushColor(hdc, pal.windowBg);
    return FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))) != 0 ? 1 : 0;
  }
  case WM_DPICHANGED:
    self->OnDpiChanged(HIWORD(wParam), reinterpret_cast<const RECT *>(lParam));
    return 0;
  case WM_DISPLAYCHANGE: {
    // Monitor unplugged/resolution changed: a bar left lost or
    // clipped outside every work area is refit through the DPI path
    // (rect fitted into the nearest work area, SWP_NOACTIVATE so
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
    // the matching WM_LBUTTONUP will never arrive here, so end the
    // drag/pressed state now instead of the bar sticking to the mouse
    // (and idle dimming staying suppressed). No ReleaseCapture:
    // capture is already gone. WM_LBUTTONUP snapshots its state
    // before its own ReleaseCapture, so re-entering here from there
    // cannot eat the click or the moved-position save.
    if (reinterpret_cast<HWND>(lParam) != hwnd) {
      self->CancelDrag();
    }
    return 0;
  case WM_CANCELMODE:
    self->CancelDrag();
    return 0;
  case WM_TIMER:
    self->OnTimer(wParam);
    return 0;
  case WM_MOUSEMOVE: {
    self->ResetIdleTimer();
    if (self->dragging_) {
      POINT cur{};
      GetCursorPos(&cur);
      const int dx = cur.x - self->dragStartCursor_.x;
      const int dy = cur.y - self->dragStartCursor_.y;
      if (std::abs(dx) > 4 || std::abs(dy) > 4) {
        if (!self->movedDuringDrag_) {
          self->movedDuringDrag_ = true;
          InvalidateRect(hwnd, nullptr, FALSE);
        }
      }
      if (self->movedDuringDrag_) {
        RECT rc{.left = self->dragStartWin_.x + dx,
                .top = self->dragStartWin_.y + dy,
                .right = self->dragStartWin_.x + dx + self->width_,
                .bottom = self->dragStartWin_.y + dy + self->height_};
        draw::ClampRectToMonitorWorkArea(rc);
        SetWindowPos(hwnd, HWND_TOPMOST, rc.left, rc.top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
      }
      return 0;
    }
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    const Zone z = self->HitTest(pt);
    if (z != self->hoverZone_) {
      self->hoverZone_ = z;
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
    if (self->hoverZone_ != Zone::None) {
      self->hoverZone_ = Zone::None;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN: {
    self->ResetIdleTimer();
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    self->downZone_ = self->HitTest(pt);
    InvalidateRect(hwnd, nullptr, FALSE);
    self->dragging_ = true;
    self->movedDuringDrag_ = false;
    GetCursorPos(&self->dragStartCursor_);
    RECT rc{};
    GetWindowRect(hwnd, &rc);
    self->dragStartWin_ = {.x = rc.left, .y = rc.top};
    SetCapture(hwnd);
    return 0;
  }
  case WM_LBUTTONUP: {
    // Snapshot and clear the drag state before ReleaseCapture: it
    // synchronously sends WM_CAPTURECHANGED, whose reset must not eat
    // the click or the moved-position save handled below.
    const bool wasDragging = self->dragging_;
    const bool moved = self->movedDuringDrag_;
    const Zone downZone = self->downZone_;
    self->dragging_ = false;
    self->movedDuringDrag_ = false;
    self->downZone_ = Zone::None;
    if (wasDragging) {
      ReleaseCapture();
      if (moved) {
        self->SaveDraggedPosition();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
      }
    }
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    const Zone upZ = self->HitTest(pt);
    if (upZ != Zone::None && upZ == downZone) {
      // Mirror the click in the virtual focus model without taking
      // real keyboard focus away from the typing application.
      self->SetFocusZone(upZ, false);
      self->HandleZoneClick(upZ);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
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
    {
      const int id = static_cast<int>(wParam);
      if (id >= 1 && id <= 4) {
        self->SetFocusZone(static_cast<Zone>(id - 1), true);
      }
      return 0;
    }
  case WM_PAINT:
    self->OnPaint(hwnd);
    return 0;
  default:
    break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace suborno::app
