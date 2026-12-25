// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "AboutWindow.h"
#include "AccessibilityProvider.h"
#include "Theme.h"
#include "ThemeDraw.h"
#include "tsf/Define.h"
#include "tsf/Globals.h"

#include <commctrl.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace suborno::app {

namespace {
constexpr wchar_t kAboutClassName[] = L"SubornoModernAboutWindow";
constexpr wchar_t kViewerClassName[] = L"SubornoLicenseViewerWindow";
constexpr int kAboutLogicalWidth = 480;
constexpr int kAboutLogicalHeight = 400;
constexpr int kViewerLogicalWidth = 600;
constexpr int kViewerLogicalHeight = 460;

// The viewer is not a dialog, so no dialog manager routes Tab or Escape
// for its read-only edit (BUG-008). The edit is the only Tab stop: Tab
// keeps focus on it instead of beeping or inserting, Escape closes the
// viewer like the other surfaces.
LRESULT CALLBACK ViewerEditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR /*subclassId*/, DWORD_PTR refData) {
  if (msg == WM_KEYDOWN && wParam == VK_TAB) {
    return 0;
  }
  if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
    ShowWindow(GetParent(hwnd), SW_HIDE);
    return 0;
  }
  if (msg == WM_NCDESTROY) {
    RemoveWindowSubclass(hwnd, ViewerEditSubclassProc, 1);
  }
  (void)refData;
  return DefSubclassProc(hwnd, msg, wParam, lParam);
}
} // namespace

AboutWindow::AboutWindow(HINSTANCE hInst) : hInst_(hInst) {}
AboutWindow::~AboutWindow() {
  Destroy();
}

void AboutWindow::RebuildFonts() {
  if (fontTitle_)
    DeleteObject(fontTitle_);
  if (fontBig_)
    DeleteObject(fontBig_);
  if (fontBody_)
    DeleteObject(fontBody_);
  if (fontSmall_)
    DeleteObject(fontSmall_);
  fontTitle_ = draw::CreateUiFont(dpi_, 10, FW_SEMIBOLD, L"Segoe UI");
  fontBig_ = draw::CreateUiFont(dpi_, 20, FW_BOLD, L"Segoe UI");
  fontBody_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Segoe UI");
  fontSmall_ = draw::CreateUiFont(dpi_, 9, FW_NORMAL, L"Segoe UI");
}

void AboutWindow::Show(suborno::engine::ThemeId theme, bool openLicenseDirectly) {
  theme_ = theme;
  checkedUpdates_ = false;

  if (openLicenseDirectly) {
    // LoadLicenseFileText(true) is the open-source notices document, not
    // the GPL. The direct license view must show the complete GPL text
    // from the packaged LICENSE file, exactly like the About button does.
    OpenTextViewer(L"GNU General Public License v3.0", LoadLicenseFileText(false));
    return;
  }

  if (!hwnd_) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = AboutWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kAboutClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, kAboutClassName, L"About Suborno", WS_POPUP, 0, 0,
                            width_, height_, nullptr, nullptr, hInst_, this);
    if (!hwnd_)
      return;

    RECT wa{.left = 0,
            .top = 0,
            .right = GetSystemMetrics(SM_CXSCREEN),
            .bottom = GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    // Cap the effective DPI so the fixed layout fits the work area
    // whole instead of centering an oversized window off-screen.
    dpi_ = draw::FitDpiForLogicalSize(GetDpiForWindow(hwnd_), kAboutLogicalWidth,
                                      kAboutLogicalHeight, wa);
    width_ = draw::DpiScale(kAboutLogicalWidth, dpi_);
    height_ = draw::DpiScale(kAboutLogicalHeight, dpi_);
    RebuildFonts();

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
    draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(10, dpi_));
  } else {
    // Existing window: a display change while hidden may have left it
    // lost or clipped, and WM_DISPLAYCHANGE delivery to a hidden
    // window is not something to rely on, so Show() is the recovery
    // point. Refit through the DPI path only when under 99% of the
    // rect lies inside the work areas; a still-visible position,
    // including a multi-monitor straddle, is left exactly where the
    // user put it. The DPI path moves with SWP_NOACTIVATE, so this
    // adds no focus change beyond Show()'s own foreground/focus.
    RECT current{};
    if (GetWindowRect(hwnd_, &current) && !draw::RectMostlyVisibleOnWorkAreas(current)) {
      WndProc(hwnd_, WM_DPICHANGED, MAKELPARAM(0, GetDpiForWindow(hwnd_)),
              reinterpret_cast<LPARAM>(&current));
    }
  }

  auto s = [this](int px) { return draw::DpiScale(px, dpi_); };
  rcClose_ = {.left = width_ - s(38), .top = s(6), .right = width_ - s(6), .bottom = s(38)};
  rcCheckUpdate_ = {
      .left = width_ - s(172), .top = s(10), .right = width_ - s(48), .bottom = s(36)};
  const int btnW = s(176);
  const int btnH = s(36);
  const int gap = s(16);
  const int totalBtnW = btnW * 2 + gap;
  const int bx = (width_ - totalBtnW) / 2;
  const int by = height_ - s(56);
  rcLicenseBtn_ = {.left = bx, .top = by, .right = bx + btnW, .bottom = by + btnH};
  rcOssBtn_ = {
      .left = bx + btnW + gap, .top = by, .right = bx + btnW + gap + btnW, .bottom = by + btnH};

  focusId_ = 2;
  focusRingVisible_ = true;
  // A press on Close hides on button-down, so its mouse-leave may
  // never arrive; never reopen with that hover still painted.
  hoverId_ = 0;
  ShowWindow(hwnd_, SW_SHOWNORMAL);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void AboutWindow::Activate(int id) {
  switch (id) {
  case 1:
    // Release any press capture and clear hover before the hide: a
    // hidden window cannot rely on receiving the button-up.
    hoverId_ = 0;
    if (GetCapture() == hwnd_) {
      ReleaseCapture();
    }
    ShowWindow(hwnd_, SW_HIDE);
    break;
  case 2:
    checkedUpdates_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
    break;
  case 3:
    OpenTextViewer(L"GNU General Public License v3.0", LoadLicenseFileText(false));
    break;
  case 4:
    OpenTextViewer(L"Open Source Licenses & Attribution", LoadLicenseFileText(true));
    break;
  default:
    break;
  }
}

void AboutWindow::SetFocusId(int id, bool keyboard) {
  if (id < 1 || id > 4) {
    return;
  }
  focusId_ = id;
  focusRingVisible_ = keyboard;
  InvalidateRect(hwnd_, nullptr, FALSE);
}

bool AboutWindow::OnKeyDown(WPARAM key) {
  if (key == VK_TAB) {
    // Tab order: Check for Updates, License, Open Source Licenses, Close.
    const int order[4] = {2, 3, 4, 1};
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    int index = 0;
    for (int i = 0; i < 4; ++i) {
      if (order[i] == focusId_) {
        index = i;
        break;
      }
    }
    index = (index + (shift ? 3 : 1)) % 4;
    SetFocusId(order[index], true);
    return true;
  }
  if (key == VK_ESCAPE) {
    ShowWindow(hwnd_, SW_HIDE);
    return true;
  }
  if (key == VK_RETURN || key == VK_SPACE) {
    Activate(focusId_);
    return true;
  }
  return false;
}

void AboutWindow::Destroy() {
  if (hwndViewer_) {
    DestroyWindow(hwndViewer_);
    hwndViewer_ = nullptr;
    hwndViewerLabel_ = nullptr;
    hwndViewerEdit_ = nullptr;
  }
  if (viewerFont_) {
    DeleteObject(viewerFont_);
    viewerFont_ = nullptr;
  }
  if (viewerBgBrush_) {
    DeleteObject(viewerBgBrush_);
    viewerBgBrush_ = nullptr;
  }
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (fontTitle_) {
    DeleteObject(fontTitle_);
    fontTitle_ = nullptr;
  }
  if (fontBig_) {
    DeleteObject(fontBig_);
    fontBig_ = nullptr;
  }
  if (fontBody_) {
    DeleteObject(fontBody_);
    fontBody_ = nullptr;
  }
  if (fontSmall_) {
    DeleteObject(fontSmall_);
    fontSmall_ = nullptr;
  }
}

void AboutWindow::RefreshTheme(suborno::engine::ThemeId theme) {
  theme_ = theme;
  if (hwnd_ && IsWindowVisible(hwnd_)) {
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

std::wstring AboutWindow::LoadLicenseFileText(bool openSourceNotice) const {
  const std::wstring modDir = suborno::tsf::GetModuleDirectory(hInst_);
  // The installer packages the upstream GPL text as {app}\\LICENSE (no
  // .md suffix). Keep the source-tree documentation path for attribution.
  const wchar_t *rel = openSourceNotice ? L"docs\\LICENSE_COMPLIANCE.md" : L"LICENSE";
  std::wstring paths[3] = {
      modDir + L"\\" + rel,
      modDir + L"\\..\\..\\" + rel,
      modDir + L"\\..\\..\\..\\" + rel,
  };
  for (const auto &p : paths) {
    std::ifstream in(std::filesystem::path(p), std::ios::binary);
    if (in.is_open()) {
      std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      std::string crlf;
      crlf.reserve(raw.size() + 128);
      for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\n' && (i == 0 || raw[i - 1] != '\r')) {
          crlf.push_back('\r');
        }
        crlf.push_back(raw[i]);
      }
      return draw::Utf8ToWide(crlf);
    }
  }

  if (openSourceNotice) {
    return L"SUBORNO IME — OPEN SOURCE LICENSES & ATTRIBUTION\r\n"
           L"===================================================\r\n\r\n"
           L"1. Suborno IME (C++23 / TSF / Win32 UI)\r\n"
           L"   License: GNU General Public License v3.0 or later (GPL-3.0-or-later)\r\n\r\n"
           L"2. BornoTSF / Borno Desktop (Reference Inspiration & Baseline Architecture)\r\n"
           L"   Author: Jayed Ahsan Saad — GNU GPL v3.0 or later\r\n\r\n"
           L"3. cppAvroPhonetic (Avro Phonetic Rule Logic)\r\n"
           L"   Copyright (C) 2014-2015 Muhammad Mominul Huque; based on Avro\r\n"
           L"   Phonetic by Dr. Mehdi Hasan Khan / OmicronLab\r\n"
           L"   License: GNU General Public License v3.0 or later (GPL-3.0-or-later)\r\n\r\n"
           L"4. Khipro (bn-khipro.mim layout specification)\r\n"
           L"   Copyright (C) 2024 rank_coder\r\n"
           L"   License: MIT License\r\n\r\n"
           L"5. borno-lite (legacy .kbl layouts and bundled images)\r\n"
           L"   Project: JayedAhsan/borno-lite\r\n"
           L"   License: GNU General Public License v3.0 (GPL-3.0)\r\n\r\n"
           L"6. Noto Sans Bengali (bundled font)\r\n"
           L"   Copyright 2022 The Noto Project Authors\r\n"
           L"   License: SIL Open Font License 1.1 (see licenses/NotoSansBengali-OFL.txt)\r\n\r\n"
           L"7. National (Jatiyo) & Probhat Fixed Layouts\r\n"
           L"   Pure C++23 deterministic table implementation.\r\n";
  }

  // Never substitute a short summary for the complete GPL text. The
  // packaged LICENSE file is the authoritative copy; show an explicit error
  // if packaging or installation omitted it so the failure is diagnosable.
  return L"Unable to load the complete GNU General Public License v3.0 text.\r\n"
         L"The installed LICENSE file could not be found or read.\r\n\r\n"
         L"Please repair or reinstall Suborno IME. The full license must be\r\n"
         L"available from the LICENSE file in the application installation folder.\r\n";
}

void AboutWindow::OpenTextViewer(const wchar_t *title, const std::wstring &body) {
  const auto &pal = suborno::tsf::GetThemePalette(theme_);
  if (viewerBgBrush_)
    DeleteObject(viewerBgBrush_);
  viewerBgBrush_ = CreateSolidBrush(pal.cardBg);

  if (!hwndViewer_) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = AboutWindow::ViewerWndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kViewerClassName;
    RegisterClassExW(&wc);

    RECT wa{.left = 0,
            .top = 0,
            .right = GetSystemMetrics(SM_CXSCREEN),
            .bottom = GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    // dpi_ belongs to the About window (and is still the 96 default on
    // the direct-license path); seed from it only as a guess, then
    // adopt the viewer window's own DPI once it exists.
    viewerDpi_ = draw::FitDpiForLogicalSize(hwnd_ ? GetDpiForWindow(hwnd_) : dpi_,
                                            kViewerLogicalWidth, kViewerLogicalHeight, wa);
    const int vw = draw::DpiScale(kViewerLogicalWidth, viewerDpi_);
    const int vh = draw::DpiScale(kViewerLogicalHeight, viewerDpi_);
    RECT rc{.left = wa.left + ((wa.right - wa.left - vw) / 2),
            .top = wa.top + ((wa.bottom - wa.top - vh) / 2),
            .right = 0,
            .bottom = 0};
    rc.right = rc.left + vw;
    rc.bottom = rc.top + vh;
    draw::FitRectToWorkArea(rc, wa);

    hwndViewer_ =
        CreateWindowExW(WS_EX_APPWINDOW, kViewerClassName, title,
                        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX, rc.left, rc.top,
                        rc.right - rc.left, rc.bottom - rc.top, hwnd_, nullptr, hInst_, this);
    if (!hwndViewer_)
      return;

    const RECT viewerWa = draw::MonitorWorkAreaForRect(rc);
    viewerDpi_ = draw::FitDpiForLogicalSize(GetDpiForWindow(hwndViewer_), kViewerLogicalWidth,
                                            kViewerLogicalHeight, viewerWa);
    if (viewerFont_)
      DeleteObject(viewerFont_);
    viewerFont_ = draw::CreateUiFont(viewerDpi_, 9, FW_NORMAL, L"Segoe UI");
    rc = {.left = viewerWa.left + ((viewerWa.right - viewerWa.left -
                                    draw::DpiScale(kViewerLogicalWidth, viewerDpi_)) /
                                   2),
          .top = viewerWa.top + ((viewerWa.bottom - viewerWa.top -
                                  draw::DpiScale(kViewerLogicalHeight, viewerDpi_)) /
                                 2),
          .right = 0,
          .bottom = 0};
    rc.right = rc.left + draw::DpiScale(kViewerLogicalWidth, viewerDpi_);
    rc.bottom = rc.top + draw::DpiScale(kViewerLogicalHeight, viewerDpi_);
    draw::FitRectToWorkArea(rc, viewerWa);
    SetWindowPos(hwndViewer_, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOZORDER);

    RECT crc{};
    GetClientRect(hwndViewer_, &crc);
    hwndViewerLabel_ = CreateWindowExW(
        0, L"STATIC", L"Document contents", WS_CHILD | WS_VISIBLE | SS_LEFT, 8, 8, crc.right - 16,
        18, hwndViewer_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(6101)), hInst_, nullptr);
    SendMessageW(hwndViewerLabel_, WM_SETFONT, reinterpret_cast<WPARAM>(viewerFont_), TRUE);

    hwndViewerEdit_ = CreateWindowExW(0, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                                          ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                      8, 30, crc.right - 16, crc.bottom - 38, hwndViewer_, nullptr,
                                      hInst_, nullptr);
    SendMessageW(hwndViewerEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(viewerFont_), TRUE);
    SetWindowSubclass(hwndViewerEdit_, ViewerEditSubclassProc, 1, 0);
  } else {
    SetWindowTextW(hwndViewer_, title);
    // Reopening after a monitor/DPI move while hidden: refresh the
    // viewer's own DPI/font and fit its (possibly user-resized) rect
    // into the work area it now sits on.
    const UINT currentDpi = GetDpiForWindow(hwndViewer_);
    if (currentDpi != 0 && currentDpi != viewerDpi_) {
      viewerDpi_ = currentDpi;
      if (viewerFont_)
        DeleteObject(viewerFont_);
      viewerFont_ = draw::CreateUiFont(viewerDpi_, 9, FW_NORMAL, L"Segoe UI");
      if (hwndViewerLabel_) {
        SendMessageW(hwndViewerLabel_, WM_SETFONT, reinterpret_cast<WPARAM>(viewerFont_), TRUE);
      }
      if (hwndViewerEdit_) {
        SendMessageW(hwndViewerEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(viewerFont_), TRUE);
      }
    }
    RECT rc{};
    if (GetWindowRect(hwndViewer_, &rc)) {
      draw::FitRectToMonitorWorkArea(rc);
      SetWindowPos(hwndViewer_, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                   SWP_NOZORDER);
    }
  }

  SetWindowTextW(hwndViewerEdit_, body.c_str());
  ShowWindow(hwndViewer_, SW_SHOWNORMAL);
  SetForegroundWindow(hwndViewer_);
  // The read-only edit is the viewer's only Tab stop (BUG-008): focus it
  // so keyboard and screen-reader users land on the document text.
  SetFocus(hwndViewerEdit_);
  InvalidateRect(hwndViewer_, nullptr, TRUE);
}

void AboutWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC screenDc = BeginPaint(hwnd, &ps);
  RECT rc{};
  GetClientRect(hwnd, &rc);

  {
    draw::BufferedPaint bp(hwnd, screenDc, rc);
    HDC hdc = bp.Dc();
    const auto &pal = suborno::tsf::GetThemePalette(theme_);
    auto s = [this](int px) { return draw::DpiScale(px, dpi_); };

    draw::FillRoundRect(hdc, rc, s(10), pal.windowBg, pal.border, 1);
    SetBkMode(hdc, TRANSPARENT);

    // Header: About Suborno + Check for Updates pill + X
    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, fontTitle_));
    SetTextColor(hdc, pal.textPrimary);
    RECT titleRc{.left = s(20), .top = s(8), .right = s(200), .bottom = s(38)};
    DrawTextW(hdc, L"সুবর্ণ সম্পর্কে", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, fontSmall_);
    draw::FillRoundRect(hdc, rcCheckUpdate_, s(14),
                        (hoverId_ == 2) ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    DrawTextW(hdc, L"হালনাগাদ দেখুন", -1, &rcCheckUpdate_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (hoverId_ == 1) {
      draw::FillRoundRect(hdc, rcClose_, s(6), pal.surfaceHover, pal.surfaceHover, 0);
    }
    RECT xr = rcClose_;
    InflateRect(&xr, -s(10), -s(10));
    draw::DrawCrossIcon(hdc, xr, pal.textSecondary);

    // Suborno logo (red/green স circle) + Title & Version block
    RECT logoRc{.left = s(40), .top = s(74), .right = s(100), .bottom = s(142)};
    draw::DrawSubornoLogo(hdc, logoRc, true, pal);

    SelectObject(hdc, fontBig_);
    SetTextColor(hdc, pal.textPrimary);
    RECT nameRc{.left = s(124), .top = s(72), .right = width_ - s(24), .bottom = s(110)};
    DrawTextW(hdc, L"সুবর্ণ", -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, fontBody_);
    RECT infoRc{.left = s(124), .top = s(114), .right = width_ - s(24), .bottom = s(184)};
    const std::wstring infoText = std::wstring{L"ভাষা আমার অধিকার, লেখা আমার শক্তি\nসংস্করণ "} +
                                  std::wstring{suborno::version::kBanglaW} +
                                  L"\nমুক্ত সফটওয়্যার (GNU GPL v3.0+)";
    DrawTextW(hdc, infoText.c_str(), -1, &infoRc, DT_LEFT | DT_NOPREFIX);

    // Clean infinity emblem + Open-source attribution matching Screenshot 19
    const int midY = s(228);
    HPEN infPen = CreatePen(PS_SOLID, 3, pal.accent);
    HPEN op = static_cast<HPEN>(SelectObject(hdc, infPen));
    HBRUSH ob = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(NULL_BRUSH)));
    const int cx = width_ / 2 - s(58);
    Ellipse(hdc, cx - s(16), midY - s(9), cx + s(2), midY + s(9));
    Ellipse(hdc, cx - s(2), midY - s(9), cx + s(16), midY + s(9));
    SelectObject(hdc, op);
    SelectObject(hdc, ob);
    DeleteObject(infPen);

    SelectObject(hdc, fontBig_);
    SetTextColor(hdc, pal.textSecondary);
    RECT brandRc{
        .left = cx + s(22), .top = midY - s(18), .right = width_ - s(40), .bottom = midY + s(18)};
    DrawTextW(hdc, L"suborno", -1, &brandRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, fontSmall_);
    SetTextColor(hdc, pal.textSecondary);
    RECT copyRc{.left = s(20), .top = s(254), .right = width_ - s(20), .bottom = s(322)};
    if (checkedUpdates_) {
      SetTextColor(hdc, pal.accent);
      DrawTextW(hdc, L"হালনাগাদ সেটিংস থেকে দেখুন", -1, &copyRc, DT_CENTER | DT_SINGLELINE);
    } else {
      DrawTextW(hdc,
                L"Avro · Khipro · National · Probhat — একবার বাছলেই সব অ্যাপে বাংলা\n"
                L"GNU GPL v3.0 or later  •  Open Source Software\nDerived from BornoTSF, "
                L"cppAvroPhonetic & Khipro",
                -1, &copyRc, DT_CENTER | DT_NOPREFIX);
    }

    // Bottom buttons: License (GPLv3) and Open Source Licenses
    SelectObject(hdc, fontBody_);
    SetTextColor(hdc, pal.textPrimary);
    draw::FillRoundRect(hdc, rcLicenseBtn_, s(18),
                        (hoverId_ == 3) ? pal.surfaceHover : pal.surfaceBg, pal.border, 1);
    DrawTextW(hdc, L"লাইসেন্স (GPLv3)", -1, &rcLicenseBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    draw::FillRoundRect(hdc, rcOssBtn_, s(18), (hoverId_ == 4) ? pal.surfaceHover : pal.surfaceBg,
                        pal.border, 1);
    DrawTextW(hdc, L"মুক্ত সফটওয়্যারের লাইসেন্স", -1, &rcOssBtn_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Keyboard focus ring (BUG-008): accent outline around the focused
    // virtual button, shown only for keyboard navigation.
    if (focusRingVisible_ && GetFocus() == hwnd) {
      RECT ring = focusId_ == 1   ? rcClose_
                  : focusId_ == 2 ? rcCheckUpdate_
                  : focusId_ == 3 ? rcLicenseBtn_
                                  : rcOssBtn_;
      InflateRect(&ring, s(2), s(2));
      HPEN pen = CreatePen(PS_SOLID, std::max(1, s(2)), pal.accent);
      HGDIOBJ oldPen = SelectObject(hdc, pen);
      HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
      RoundRect(hdc, ring.left, ring.top, ring.right, ring.bottom, s(8), s(8));
      SelectObject(hdc, oldBrush);
      SelectObject(hdc, oldPen);
      DeleteObject(pen);
    }

    SelectObject(hdc, oldF);
  }
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK AboutWindow::ViewerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  AboutWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<AboutWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<AboutWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): rebuilt on every getter; the
    // guard keeps an outliving provider from touching freed state.
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<AboutWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      std::vector<AccessibilityElement> elements{
          {.id = 6101,
           .name = L"Document contents",
           .bounds = {},
           .controlType = UIA_TextControlTypeId,
           .enabled = true,
           .invoke = false,
           .hwnd = self->hwndViewerLabel_,
           .labeledById = 0},
          {.id = 6102,
           .name = L"Document contents",
           .bounds = {},
           .controlType = UIA_EditControlTypeId,
           .enabled = true,
           .invoke = false,
           .hwnd = self->hwndViewerEdit_,
           .labeledById = 6101},
      };
      // The edit is a real native Tab stop (WS_TABSTOP, focused on open);
      // the label is not focusable. HasKeyboardFocus for the edit comes
      // from the provider's native-child focus path.
      elements[1].keyboardFocusable = true;
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"License document", buildElements,
                                     result)) {
      return result;
    }
  }

  switch (msg) {
  case WM_DPICHANGED: {
    // Resizable viewer: the suggested rect (which rescales the user's
    // chosen size) is the right size basis, fitted into the new
    // monitor's work area. Apply it even when the DPI value is
    // unchanged, and never touch the About window's dpi_/width_/
    // height_/fonts -- this window may be on another monitor.
    const UINT newDpi = HIWORD(wParam);
    if (newDpi != 0 && newDpi != self->viewerDpi_) {
      self->viewerDpi_ = newDpi;
      if (self->viewerFont_)
        DeleteObject(self->viewerFont_);
      self->viewerFont_ = draw::CreateUiFont(self->viewerDpi_, 9, FW_NORMAL, L"Segoe UI");
      if (self->hwndViewerLabel_) {
        SendMessageW(self->hwndViewerLabel_, WM_SETFONT,
                     reinterpret_cast<WPARAM>(self->viewerFont_), TRUE);
      }
      if (self->hwndViewerEdit_) {
        SendMessageW(self->hwndViewerEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(self->viewerFont_),
                     TRUE);
      }
    }
    const auto *suggested = reinterpret_cast<const RECT *>(lParam);
    RECT rc{};
    if (suggested != nullptr && suggested->right > suggested->left &&
        suggested->bottom > suggested->top) {
      rc = *suggested;
    } else if (!GetWindowRect(hwnd, &rc)) {
      rc = RECT{.left = 0, .top = 0, .right = kViewerLogicalWidth, .bottom = kViewerLogicalHeight};
    }
    draw::FitRectToWorkArea(rc, draw::MonitorWorkAreaForRect(rc));
    SetWindowPos(hwnd, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(hwnd, nullptr, TRUE);
    return 0;
  }
  case WM_DISPLAYCHANGE: {
    // Monitor unplugged/resolution changed while the viewer is open:
    // pull a lost/clipped viewer back into a work area, but leave a
    // still-visible position (including a multi-monitor straddle)
    // exactly where the user put it. The viewer has no capture state
    // of its own -- caption drag/resize is DefWindowProc's -- so only
    // the position needs recovery here.
    RECT current{};
    if (GetWindowRect(hwnd, &current) && !draw::RectMostlyVisibleOnWorkAreas(current)) {
      draw::FitRectToMonitorWorkArea(current);
      SetWindowPos(hwnd, nullptr, current.left, current.top, current.right - current.left,
                   current.bottom - current.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    return 0;
  }
  case WM_SIZE: {
    const int clientWidth = LOWORD(lParam);
    const int clientHeight = HIWORD(lParam);
    if (self->hwndViewerLabel_) {
      SetWindowPos(self->hwndViewerLabel_, nullptr, 8, 8, clientWidth > 16 ? clientWidth - 16 : 0,
                   18, SWP_NOZORDER);
    }
    if (self->hwndViewerEdit_) {
      SetWindowPos(self->hwndViewerEdit_, nullptr, 8, 30, clientWidth > 16 ? clientWidth - 16 : 0,
                   clientHeight > 38 ? clientHeight - 38 : 0, SWP_NOZORDER);
    }
    return 0;
  }
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLOREDIT: {
    HDC hdc = reinterpret_cast<HDC>(wParam);
    const auto &pal = suborno::tsf::GetThemePalette(self->theme_);
    SetTextColor(hdc, pal.textPrimary);
    SetBkColor(hdc, pal.cardBg);
    return reinterpret_cast<LRESULT>(self->viewerBgBrush_);
  }
  case WM_CLOSE:
    ShowWindow(hwnd, SW_HIDE);
    return 0;
  default:
    return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
}

LRESULT CALLBACK AboutWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  AboutWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<AboutWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<AboutWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): rebuilt on every getter; the
    // guard keeps an outliving provider from touching freed state.
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<AboutWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      std::vector<AccessibilityElement> elements{
          {.id = 1,
           .name = L"Close About",
           .bounds = self->rcClose_,
           .controlType = UIA_ButtonControlTypeId},
          {.id = 2,
           .name = L"Check for Updates",
           .bounds = self->rcCheckUpdate_,
           .controlType = UIA_ButtonControlTypeId},
          {.id = 3,
           .name = L"Open GNU General Public License",
           .bounds = self->rcLicenseBtn_,
           .controlType = UIA_ButtonControlTypeId},
          {.id = 4,
           .name = L"Open Open Source Licenses",
           .bounds = self->rcOssBtn_,
           .controlType = UIA_ButtonControlTypeId},
      };
      // All four buttons are really in the window's Tab order (BUG-008).
      for (auto &element : elements) {
        element.keyboardFocusable = true;
        element.hasKeyboardFocus = element.id == self->focusId_;
      }
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"About Suborno", buildElements,
                                     result)) {
      return result;
    }
  }

  switch (msg) {
  case WM_ERASEBKGND:
    return 1;
  case WM_DPICHANGED: {
    // No early return on unchanged DPI: the suggested rect still has
    // to be applied, and dpi_ may hold a work-area-capped value below
    // the system DPI that a larger monitor now allows in full.
    const UINT newDpi = HIWORD(wParam);
    const auto *suggested = reinterpret_cast<const RECT *>(lParam);
    RECT current{};
    GetWindowRect(hwnd, &current);
    const RECT wa = draw::MonitorWorkAreaForRect((suggested != nullptr) ? *suggested : current);
    self->dpi_ = draw::FitDpiForLogicalSize((newDpi != 0) ? newDpi : self->dpi_, kAboutLogicalWidth,
                                            kAboutLogicalHeight, wa);
    self->width_ = draw::DpiScale(kAboutLogicalWidth, self->dpi_);
    self->height_ = draw::DpiScale(kAboutLogicalHeight, self->dpi_);
    self->RebuildFonts();
    const RECT rc = draw::DpiChangedWindowRect(hwnd, suggested, self->width_, self->height_);
    self->width_ = rc.right - rc.left;
    self->height_ = rc.bottom - rc.top;
    auto s = [self](int px) { return draw::DpiScale(px, self->dpi_); };
    self->rcClose_ = {
        .left = self->width_ - s(38), .top = s(6), .right = self->width_ - s(6), .bottom = s(38)};
    self->rcCheckUpdate_ = {.left = self->width_ - s(172),
                            .top = s(10),
                            .right = self->width_ - s(48),
                            .bottom = s(36)};
    const int btnW = s(176);
    const int btnH = s(36);
    const int gap = s(16);
    const int bx = (self->width_ - (btnW * 2 + gap)) / 2;
    const int by = self->height_ - s(56);
    self->rcLicenseBtn_ = {.left = bx, .top = by, .right = bx + btnW, .bottom = by + btnH};
    self->rcOssBtn_ = {
        .left = bx + btnW + gap, .top = by, .right = bx + btnW + gap + btnW, .bottom = by + btnH};
    SetWindowPos(hwnd, nullptr, rc.left, rc.top, self->width_, self->height_,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd, s(10));
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case WM_DISPLAYCHANGE: {
    // Monitor unplugged/resolution changed: a window left lost or
    // clipped outside every work area is refit through the same path
    // as a DPI change (effective DPI re-capped, layout rescaled, rect
    // fitted into the nearest work area); a still-visible position,
    // including a multi-monitor straddle, is left exactly as placed.
    RECT current{};
    if (GetWindowRect(hwnd, &current) && !draw::RectMostlyVisibleOnWorkAreas(current)) {
      return WndProc(hwnd, WM_DPICHANGED, MAKELPARAM(0, GetDpiForWindow(hwnd)),
                     reinterpret_cast<LPARAM>(&current));
    }
    return 0;
  }
  case WM_CAPTURECHANGED:
    // Capture was taken away (Alt+Tab, another window, system dialog):
    // the matching WM_LBUTTONUP will never arrive here, so end the
    // title-bar drag now instead of sticking to the mouse. Hover
    // clears too when another window took capture; our own
    // ReleaseCapture in WM_LBUTTONUP reports no new capture window
    // (lParam null) and the mouse is still over the button, so hover
    // must survive that re-entry. No ReleaseCapture here: capture is
    // already gone.
    if (reinterpret_cast<HWND>(lParam) != hwnd) {
      self->dragging_ = false;
      if (lParam != 0 && self->hoverId_ != 0) {
        self->hoverId_ = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
    }
    return 0;
  case WM_CANCELMODE:
    self->dragging_ = false;
    if (self->hoverId_ != 0) {
      self->hoverId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_MOUSEMOVE: {
    if (self->dragging_) {
      POINT cur{};
      GetCursorPos(&cur);
      SetWindowPos(hwnd, nullptr, self->dragStartWin_.x + (cur.x - self->dragStartCursor_.x),
                   self->dragStartWin_.y + (cur.y - self->dragStartCursor_.y), 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER);
      return 0;
    }
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    int nh = 0;
    if (PtInRect(&self->rcClose_, pt))
      nh = 1;
    else if (PtInRect(&self->rcCheckUpdate_, pt))
      nh = 2;
    else if (PtInRect(&self->rcLicenseBtn_, pt))
      nh = 3;
    else if (PtInRect(&self->rcOssBtn_, pt))
      nh = 4;
    if (nh != self->hoverId_) {
      self->hoverId_ = nh;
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
    if (self->hoverId_ != 0) {
      self->hoverId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    const int hitId = PtInRect(&self->rcClose_, pt)         ? 1
                      : PtInRect(&self->rcCheckUpdate_, pt) ? 2
                      : PtInRect(&self->rcLicenseBtn_, pt)  ? 3
                      : PtInRect(&self->rcOssBtn_, pt)      ? 4
                                                            : 0;
    if (hitId != 0) {
      SetFocus(hwnd);
      self->SetFocusId(hitId, false);
      // Capture before activating (still on button-down, timing
      // unchanged) so the button-up reaches this window even when
      // released outside it or over the license viewer Activate may
      // open. Close releases capture again before hiding.
      // SetCapture does not move keyboard focus.
      SetCapture(hwnd);
      self->Activate(hitId);
      return 0;
    }
    if (pt.y <= draw::DpiScale(44, self->dpi_)) {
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
    self->dragging_ = false;
    if (GetCapture() == hwnd) {
      ReleaseCapture();
    }
    if (wasDragging) {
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
  case WM_KILLFOCUS:
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case kAccessibilitySetFocusMessage:
    self->SetFocusId(static_cast<int>(wParam), true);
    return 0;
  case WM_CLOSE:
    ShowWindow(hwnd, SW_HIDE);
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
