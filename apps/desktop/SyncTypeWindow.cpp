// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

// Must precede <windows.h> inside this TU for clean Winsock2 definitions
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "AccessibilityProvider.h"
#include "SyncTypeWindow.h"
#include "Theme.h"
#include "ThemeDraw.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace suborno::app {

namespace {

constexpr wchar_t kSyncTypeClassName[] = L"SubornoSyncTypeWindow";
constexpr int kSyncLogicalWidth = 360;
constexpr int kSyncLogicalHeight = 410;

// Compact ISO/IEC 18004 QR Code Version 2-L (25x25) encoder with GF(256) Reed-Solomon ECC
class QrVersion2Encoder {
public:
  static constexpr int kSize = 25;

  static std::array<uint8_t, kSize * kSize> Encode(const std::string &payload) {
    // Version 2-L capacity: 34 data codewords, 10 ECC codewords
    std::vector<uint8_t> bits;
    auto pushBits = [&](uint32_t val, int count) {
      for (int i = count - 1; i >= 0; --i) {
        bits.push_back(static_cast<uint8_t>((val >> i) & 1U));
      }
    };

    const size_t len = std::min<size_t>(payload.size(), 32);
    pushBits(0x4U, 4); // Byte mode
    pushBits(static_cast<uint32_t>(len), 8);
    for (size_t i = 0; i < len; ++i) {
      pushBits(static_cast<uint8_t>(payload[i]), 8);
    }
    const size_t totalDataBits = 34 * 8;
    const size_t term = std::min<size_t>(4, totalDataBits - bits.size());
    pushBits(0, static_cast<int>(term));
    while (bits.size() % 8 != 0)
      bits.push_back(0);

    std::vector<uint8_t> codewords(34, 0);
    for (size_t i = 0; i < bits.size() / 8; ++i) {
      uint8_t b = 0;
      for (int k = 0; k < 8; ++k) {
        b = static_cast<uint8_t>((b << 1) | bits[i * 8 + static_cast<size_t>(k)]);
      }
      codewords[i] = b;
    }
    const uint8_t pads[2] = {0xEC, 0x11};
    size_t padIdx = 0;
    for (size_t i = bits.size() / 8; i < 34; ++i) {
      codewords[i] = pads[padIdx++ & 1U];
    }

    // GF(256) RS ECC with 10 error-correction codewords (poly 0x11D)
    const uint8_t gen[11] = {1, 216, 194, 159, 111, 199, 94, 95, 113, 157, 193};
    std::array<uint8_t, 10> ecc{};
    auto gfMul = [](uint8_t a, uint8_t b) -> uint8_t {
      uint8_t res = 0;
      for (int i = 0; i < 8; ++i) {
        if (b & 1U)
          res ^= a;
        const bool hi = (a & 0x80U) != 0;
        a <<= 1;
        if (hi)
          a ^= 0x1DU;
        b >>= 1;
      }
      return res;
    };
    for (uint8_t d : codewords) {
      const uint8_t factor = static_cast<uint8_t>(d ^ ecc[0]);
      for (int i = 0; i < 9; ++i)
        ecc[static_cast<size_t>(i)] = ecc[static_cast<size_t>(i + 1)];
      ecc[9] = 0;
      for (int i = 0; i < 10; ++i) {
        ecc[static_cast<size_t>(i)] ^= gfMul(gen[i + 1], factor);
      }
    }
    for (uint8_t e : ecc)
      codewords.push_back(e);

    // Populate base function patterns
    std::array<uint8_t, kSize * kSize> mod{};
    std::array<uint8_t, kSize * kSize> isFunc{};
    auto setFunc = [&](int x, int y, bool dark) {
      if (x >= 0 && x < kSize && y >= 0 && y < kSize) {
        mod[static_cast<size_t>(y * kSize + x)] = dark ? 1 : 0;
        isFunc[static_cast<size_t>(y * kSize + x)] = 1;
      }
    };
    auto drawFinder = [&](int ox, int oy) {
      for (int dy = -1; dy <= 7; ++dy) {
        for (int dx = -1; dx <= 7; ++dx) {
          const bool sep = (dx == -1 || dx == 7 || dy == -1 || dy == 7);
          const bool border = (dx == 0 || dx == 6 || dy == 0 || dy == 6);
          const bool center = (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4);
          setFunc(ox + dx, oy + dy, !sep && (border || center));
        }
      }
    };
    drawFinder(0, 0);
    drawFinder(kSize - 7, 0);
    drawFinder(0, kSize - 7);

    // Alignment pattern at (18, 18) for Version 2
    for (int dy = -2; dy <= 2; ++dy) {
      for (int dx = -2; dx <= 2; ++dx) {
        const bool dark = (std::max(std::abs(dx), std::abs(dy)) != 1);
        setFunc(18 + dx, 18 + dy, dark);
      }
    }

    // Timing patterns
    for (int i = 8; i < kSize - 8; ++i) {
      setFunc(i, 6, (i % 2) == 0);
      setFunc(6, i, (i % 2) == 0);
    }
    setFunc(8, kSize - 8, true);

    // Format info placeholders (will be filled with mask 0, ECL L = 01 -> 0x77C4)
    auto applyFormat = [&](uint16_t fmt) {
      for (int i = 0; i <= 5; ++i)
        setFunc(8, i, ((fmt >> i) & 1U) != 0);
      setFunc(8, 7, ((fmt >> 6) & 1U) != 0);
      setFunc(8, 8, ((fmt >> 7) & 1U) != 0);
      setFunc(7, 8, ((fmt >> 8) & 1U) != 0);
      for (int i = 9; i < 15; ++i)
        setFunc(14 - i, 8, ((fmt >> i) & 1U) != 0);

      for (int i = 0; i <= 7; ++i)
        setFunc(kSize - 1 - i, 8, ((fmt >> i) & 1U) != 0);
      for (int i = 8; i < 15; ++i)
        setFunc(8, kSize - 15 + i, ((fmt >> i) & 1U) != 0);
    };
    applyFormat(0x77C4U); // ECL L (01), Mask 0 (000) -> BCH + XOR 0x5412 = 0x77C4

    // Zigzag placement with Mask 0: ((x + y) % 2 == 0)
    size_t bitIdx = 0;
    for (int right = kSize - 1; right >= 1; right -= 2) {
      if (right == 6)
        right = 5;
      for (int vert = 0; vert < kSize; ++vert) {
        for (int j = 0; j < 2; ++j) {
          const int x = right - j;
          const bool upward = (((right + 1) & 2) == 0);
          const int y = upward ? (kSize - 1 - vert) : vert;
          if (!isFunc[static_cast<size_t>(y * kSize + x)]) {
            bool bit = false;
            if (bitIdx < codewords.size() * 8) {
              bit = ((codewords[bitIdx / 8] >> (7 - (bitIdx % 8))) & 1U) != 0;
              ++bitIdx;
            }
            if (((x + y) % 2) == 0)
              bit = !bit;
            mod[static_cast<size_t>(y * kSize + x)] = bit ? 1 : 0;
          }
        }
      }
    }
    return mod;
  }
};

// Returns an empty string when no usable LAN address exists (offline).
// The loopback address must never be presented as a pairing IP: another
// device cannot reach this machine through 127.0.0.1.
std::wstring DetectLocalIpv4() {
  WSADATA wsa{};
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    return {};
  }
  std::wstring bestIp;
  char host[256] = {};
  if (gethostname(host, sizeof(host)) == 0) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *res = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &res) == 0 && res) {
      for (addrinfo *p = res; p != nullptr; p = p->ai_next) {
        if (!p->ai_addr)
          continue;
        auto *sin = reinterpret_cast<sockaddr_in *>(p->ai_addr);
        char buf[INET_ADDRSTRLEN] = {};
        if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) {
          const std::string ip(buf);
          if (ip != "127.0.0.1" && ip.rfind("169.254.", 0) != 0) {
            bestIp = draw::Utf8ToWide(ip);
            break;
          }
        }
      }
      freeaddrinfo(res);
    }
  }
  WSACleanup();
  return bestIp;
}

} // namespace

SyncTypeWindow::SyncTypeWindow(HINSTANCE hInst) : hInst_(hInst) {}
SyncTypeWindow::~SyncTypeWindow() {
  Destroy();
}

void SyncTypeWindow::RebuildFonts() {
  if (fontTitle_)
    DeleteObject(fontTitle_);
  if (fontBody_)
    DeleteObject(fontBody_);
  if (fontIp_)
    DeleteObject(fontIp_);
  fontTitle_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Segoe UI");
  fontBody_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Segoe UI");
  fontIp_ = draw::CreateUiFont(dpi_, 11, FW_SEMIBOLD, L"Segoe UI");
}

void SyncTypeWindow::RefreshNetworkInfo() {
  localIp_ = DetectLocalIpv4();
  copiedFeedback_ = false;
  copyFailedFeedback_ = false;
}

void SyncTypeWindow::CopyIpToClipboard() {
  copiedFeedback_ = false;
  copyFailedFeedback_ = false;

  if (localIp_.empty()) {
    // Offline: there is no pairing address to copy. Do not put a loopback
    // or placeholder address on the clipboard.
    copyFailedFeedback_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }

  if (!OpenClipboard(hwnd_)) {
    copyFailedFeedback_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }

  bool transferredOwnership = false;
  // The guard keeps (size + 1) * sizeof(wchar_t) from wrapping size_t, so
  // the allocation below is exactly large enough for the string plus its
  // terminating null, which c_str() guarantees is present.
  if (EmptyClipboard() && localIp_.size() < std::numeric_limits<size_t>::max() / sizeof(wchar_t)) {
    const size_t bytes = (localIp_.size() + 1U) * sizeof(wchar_t);
    // RAII ownership: the guard frees the allocation on every failure
    // path; only a successful SetClipboardData transfers ownership to
    // the system, and release() then disarms the guard. Every path
    // therefore frees exactly once or not at all.
    struct GlobalMemoryDeleter {
      void operator()(void *memory) const noexcept {
        GlobalFree(memory);
      }
    };
    std::unique_ptr<void, GlobalMemoryDeleter> clipboardMemory(GlobalAlloc(GMEM_MOVEABLE, bytes));
    if (clipboardMemory) {
      void *destination = GlobalLock(clipboardMemory.get());
      if (destination != nullptr) {
        std::copy_n(localIp_.c_str(), localIp_.size() + 1U, static_cast<wchar_t *>(destination));
        // A zero return is the normal fully-unlocked state. The
        // allocation remains ours until SetClipboardData succeeds.
        GlobalUnlock(clipboardMemory.get());
        if (SetClipboardData(CF_UNICODETEXT, clipboardMemory.get()) != nullptr) {
          // Ownership moved to the system; the guard must not free it.
          static_cast<void>(clipboardMemory.release());
          transferredOwnership = true;
        }
      }
    }
  }

  CloseClipboard();

  copiedFeedback_ = transferredOwnership;
  copyFailedFeedback_ = !transferredOwnership;
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void SyncTypeWindow::Show(suborno::engine::ThemeId theme) {
  theme_ = theme;
  RefreshNetworkInfo();

  if (!hwnd_) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = SyncTypeWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kSyncTypeClassName;
    RegisterClassExW(&wc);

    hwnd_ =
        CreateWindowExW(WS_EX_APPWINDOW, kSyncTypeClassName, L"Suborno SyncType — Local Pairing",
                        WS_POPUP, 0, 0, width_, height_, nullptr, nullptr, hInst_, this);
    if (!hwnd_)
      return;

    RECT wa{.left = 0,
            .top = 0,
            .right = GetSystemMetrics(SM_CXSCREEN),
            .bottom = GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    // Cap the effective DPI so the fixed layout fits the work area
    // whole instead of centering an oversized window off-screen.
    dpi_ = draw::FitDpiForLogicalSize(GetDpiForWindow(hwnd_), kSyncLogicalWidth, kSyncLogicalHeight,
                                      wa);
    width_ = draw::DpiScale(kSyncLogicalWidth, dpi_);
    height_ = draw::DpiScale(kSyncLogicalHeight, dpi_);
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
  rcClose_ = {.left = width_ - s(38), .top = s(4), .right = width_ - s(6), .bottom = s(36)};
  rcCopyBtn_ = {.left = width_ / 2 - s(56),
                .top = height_ - s(46),
                .right = width_ / 2 + s(56),
                .bottom = height_ - s(16)};

  // Reset pressed and hover alike (Layout/Settings/Welcome do the
  // same): a press that hid the window may never have delivered its
  // button-up or mouse-leave here.
  pressedId_ = 0;
  hoverId_ = 0;
  focusId_ = localIp_.empty() ? 1 : 2;
  focusRingVisible_ = true;
  ShowWindow(hwnd_, SW_SHOWNORMAL);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void SyncTypeWindow::Activate(int id) {
  if (id == 1) {
    // Release any press capture and clear pressed/hover before the
    // hide: a hidden window cannot rely on receiving the button-up.
    pressedId_ = 0;
    hoverId_ = 0;
    if (GetCapture() == hwnd_) {
      ReleaseCapture();
    }
    ShowWindow(hwnd_, SW_HIDE);
  } else if (id == 2 && !localIp_.empty()) {
    // Offline the Copy button is disabled (painted with the disabled
    // tokens and reported enabled=false through UIA); activating it
    // must not touch the clipboard.
    CopyIpToClipboard();
  }
}

void SyncTypeWindow::SetFocusId(int id, bool keyboard) {
  if (id != 1 && id != 2) {
    return;
  }
  focusId_ = id;
  focusRingVisible_ = keyboard;
  InvalidateRect(hwnd_, nullptr, FALSE);
}

bool SyncTypeWindow::OnKeyDown(WPARAM key) {
  if (key == VK_TAB) {
    // Tab order: Copy IP, then Close, wrapping around. Offline the
    // Copy button is disabled, so Close is the only stop.
    if (!localIp_.empty()) {
      SetFocusId(focusId_ == 2 ? 1 : 2, true);
    } else {
      SetFocusId(1, true);
    }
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

void SyncTypeWindow::Destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (fontTitle_) {
    DeleteObject(fontTitle_);
    fontTitle_ = nullptr;
  }
  if (fontBody_) {
    DeleteObject(fontBody_);
    fontBody_ = nullptr;
  }
  if (fontIp_) {
    DeleteObject(fontIp_);
    fontIp_ = nullptr;
  }
}

void SyncTypeWindow::RefreshTheme(suborno::engine::ThemeId theme) {
  theme_ = theme;
  if (hwnd_ && IsWindowVisible(hwnd_)) {
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void SyncTypeWindow::OnPaint(HWND hwnd) {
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

    // Titlebar + blue shield icon matching Screenshot 21
    RECT shieldRc{.left = s(14), .top = s(9), .right = s(34), .bottom = s(31)};
    draw::DrawShieldBornoBadge(hdc, shieldRc, pal.accent, true);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, pal.textPrimary);
    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, fontTitle_));
    RECT titleRc{.left = s(42), .top = s(6), .right = width_ - s(44), .bottom = s(34)};
    DrawTextW(hdc, L"Suborno SyncType - Voice Typing", -1, &titleRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (pressedId_ == 1 || hoverId_ == 1) {
      const COLORREF bg = pressedId_ == 1 ? pal.surfaceActive : pal.surfaceHover;
      draw::FillRoundRect(hdc, rcClose_, s(6), bg, bg, 0);
    }
    RECT xr = rcClose_;
    InflateRect(&xr, -s(9), -s(9));
    draw::DrawCrossIcon(hdc, xr, pal.textSecondary);

    const bool offline = localIp_.empty();

    // Header instruction lines matching Screenshot 21
    SelectObject(hdc, fontBody_);
    RECT r1{.left = s(20), .top = s(52), .right = width_ - s(20), .bottom = s(98)};
    DrawTextW(hdc,
              offline ? L"No local network connection.\nConnect to Wi-Fi or LAN, then reopen:"
                      : L"Open Suborno SyncType and scan QR\nor enter IP:",
              -1, &r1, DT_CENTER | DT_NOPREFIX);

    SelectObject(hdc, fontIp_);
    RECT rIp{.left = s(20), .top = s(98), .right = width_ - s(20), .bottom = s(126)};
    DrawTextW(hdc, offline ? L"Offline" : localIp_.c_str(), -1, &rIp,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Crisp White QR Card (25x25 modules + 2-module quiet zone)
    const int qrBoxSz = s(203); // 29 * 7 at 96 DPI
    const int qrX = (width_ - qrBoxSz) / 2;
    const int qrY = s(138);
    RECT qrBg{.left = qrX, .top = qrY, .right = qrX + qrBoxSz, .bottom = qrY + qrBoxSz};
    HBRUSH whiteBr = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(hdc, &qrBg, whiteBr);
    DeleteObject(whiteBr);

    if (offline) {
      SelectObject(hdc, fontBody_);
      SetTextColor(hdc, RGB(90, 90, 90));
      DrawTextW(hdc, L"QR unavailable\nwhile offline", -1, &qrBg,
                DT_CENTER | DT_VCENTER | DT_NOPREFIX);
      SetTextColor(hdc, pal.textPrimary);
    }
    const std::string payload =
        offline ? std::string{} : "suborno://" + draw::WideToUtf8(localIp_) + ":8765";
    const auto modules = QrVersion2Encoder::Encode(payload);
    const int totalUnits = QrVersion2Encoder::kSize + 4; // 2px quiet zone each side
    const int cellPx = std::max(1, qrBoxSz / totalUnits);
    const int gridOffsetX = qrX + (qrBoxSz - totalUnits * cellPx) / 2;
    const int gridOffsetY = qrY + (qrBoxSz - totalUnits * cellPx) / 2;

    HBRUSH blackBr = CreateSolidBrush(RGB(0, 0, 0));
    for (int y = 0; y < QrVersion2Encoder::kSize; ++y) {
      for (int x = 0; x < QrVersion2Encoder::kSize; ++x) {
        if (modules[static_cast<size_t>(y * QrVersion2Encoder::kSize + x)] != 0) {
          RECT mr{.left = gridOffsetX + (x + 2) * cellPx,
                  .top = gridOffsetY + (y + 2) * cellPx,
                  .right = gridOffsetX + (x + 3) * cellPx,
                  .bottom = gridOffsetY + (y + 3) * cellPx};
          FillRect(hdc, &mr, blackBr);
        }
      }
    }
    DeleteObject(blackBr);

    // Copy IP pill button. Offline it is disabled: flat disabled
    // surface, muted text, and no hover/pressed response.
    SelectObject(hdc, fontBody_);
    const COLORREF copyBg = offline           ? pal.surfaceDisabled
                            : pressedId_ == 2 ? pal.surfaceActive
                            : hoverId_ == 2   ? pal.surfaceHover
                                              : pal.surfaceBg;
    draw::FillRoundRect(hdc, rcCopyBtn_, s(6), copyBg, offline ? pal.subtleBorder : pal.border, 1);
    SetTextColor(hdc, offline ? pal.textDisabled : pal.textPrimary);
    const wchar_t *copyLabel = offline               ? L"Offline"
                               : copiedFeedback_     ? L"Copied!"
                               : copyFailedFeedback_ ? L"Copy failed"
                                                     : L"Copy IP";
    DrawTextW(hdc, copyLabel, -1, &rcCopyBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Keyboard focus ring (BUG-008): accent outline around the focused
    // virtual button, shown only for keyboard navigation.
    if (focusRingVisible_ && GetFocus() == hwnd) {
      RECT ring = focusId_ == 1 ? rcClose_ : rcCopyBtn_;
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

LRESULT CALLBACK SyncTypeWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  SyncTypeWindow *self = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    self = static_cast<SyncTypeWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<SyncTypeWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self)
    return DefWindowProcW(hwnd, msg, wParam, lParam);

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): the provider rebuilds this list
    // on every getter, so state never goes stale. The guard keeps a
    // provider that outlives the window from touching freed state.
    auto buildElements = [hwnd, self]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<SyncTypeWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != self) {
        return {};
      }
      // The IP address and copy feedback are owner-drawn text; without Text
      // elements a screen reader user cannot read the address they are meant
      // to type, nor learn whether copying succeeded.
      auto s = [self](int px) { return draw::DpiScale(px, self->dpi_); };
      const bool offline = self->localIp_.empty();
      const std::wstring status = offline                 ? L"Offline, no local network connection"
                                  : self->copiedFeedback_ ? L"IP address copied"
                                  : self->copyFailedFeedback_ ? L"Copy failed"
                                                              : L"Copy IP address ready";
      std::vector<AccessibilityElement> elements{
          {.id = 1,
           .name = L"Close SyncType",
           .bounds = self->rcClose_,
           .controlType = UIA_ButtonControlTypeId},
          {.id = 2,
           .name = L"Copy local IP address",
           .bounds = self->rcCopyBtn_,
           .controlType = UIA_ButtonControlTypeId},
          {.id = 3,
           .name = offline ? std::wstring{L"No local IP address, device is offline"}
                           : L"Local IP address " + self->localIp_,
           .bounds = {.left = s(20), .top = s(98), .right = self->width_ - s(20), .bottom = s(126)},
           .controlType = UIA_TextControlTypeId,
           .enabled = true,
           .invoke = false},
          {.id = 4,
           .name = status,
           .bounds = {.left = s(20),
                      .top = self->height_ - s(74),
                      .right = self->width_ - s(20),
                      .bottom = self->height_ - s(50)},
           .controlType = UIA_TextControlTypeId,
           .enabled = true,
           .invoke = false},
      };
      // Both buttons are really in the window's Tab order (BUG-008);
      // the text elements are not focusable.
      elements[0].keyboardFocusable = true;
      elements[0].hasKeyboardFocus = self->focusId_ == 1;
      elements[1].enabled = !offline;
      elements[1].keyboardFocusable = !offline;
      elements[1].hasKeyboardFocus = self->focusId_ == 2;
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"Suborno SyncType", buildElements,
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
    self->dpi_ = draw::FitDpiForLogicalSize((newDpi != 0) ? newDpi : self->dpi_, kSyncLogicalWidth,
                                            kSyncLogicalHeight, wa);
    self->width_ = draw::DpiScale(kSyncLogicalWidth, self->dpi_);
    self->height_ = draw::DpiScale(kSyncLogicalHeight, self->dpi_);
    self->RebuildFonts();
    const RECT rc = draw::DpiChangedWindowRect(hwnd, suggested, self->width_, self->height_);
    self->width_ = rc.right - rc.left;
    self->height_ = rc.bottom - rc.top;
    auto s = [self](int px) { return draw::DpiScale(px, self->dpi_); };
    self->rcClose_ = {
        .left = self->width_ - s(38), .top = s(4), .right = self->width_ - s(6), .bottom = s(36)};
    self->rcCopyBtn_ = {.left = self->width_ / 2 - s(56),
                        .top = self->height_ - s(46),
                        .right = self->width_ / 2 + s(56),
                        .bottom = self->height_ - s(16)};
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
    // the matching WM_LBUTTONUP will never arrive here, so end any
    // drag/pressed state now instead of sticking to the mouse. Hover
    // clears too when another window took capture; our own
    // ReleaseCapture in WM_LBUTTONUP reports no new capture window
    // (lParam null) and the mouse is still over the button, so hover
    // must survive that re-entry. No ReleaseCapture here: capture is
    // already gone.
    if (reinterpret_cast<HWND>(lParam) != hwnd) {
      const bool hoverStale = lParam != 0 && self->hoverId_ != 0;
      if (self->dragging_ || self->pressedId_ != 0 || hoverStale) {
        self->dragging_ = false;
        self->pressedId_ = 0;
        if (hoverStale) {
          self->hoverId_ = 0;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
      }
    }
    return 0;
  case WM_CANCELMODE:
    if (self->dragging_ || self->pressedId_ != 0 || self->hoverId_ != 0) {
      self->dragging_ = false;
      self->pressedId_ = 0;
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
    else if (PtInRect(&self->rcCopyBtn_, pt))
      nh = 2;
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
    if (self->hoverId_ != 0 || self->pressedId_ != 0) {
      self->hoverId_ = 0;
      self->pressedId_ = 0;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    if (PtInRect(&self->rcClose_, pt)) {
      self->pressedId_ = 1;
      SetFocus(hwnd);
      self->SetFocusId(1, false);
      InvalidateRect(hwnd, nullptr, FALSE);
      // Capture before activating (still on button-down, timing
      // unchanged); Activate(1) releases it again before hiding.
      // SetCapture does not move keyboard focus.
      SetCapture(hwnd);
      self->Activate(1);
      return 0;
    }
    if (PtInRect(&self->rcCopyBtn_, pt) && !self->localIp_.empty()) {
      self->pressedId_ = 2;
      SetFocus(hwnd);
      self->SetFocusId(2, false);
      InvalidateRect(hwnd, nullptr, FALSE);
      // Capture so the button-up ends the pressed look even when the
      // mouse is released outside the window.
      SetCapture(hwnd);
      self->Activate(2);
      return 0;
    }
    if (pt.y <= draw::DpiScale(40, self->dpi_)) {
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
    const bool wasPressed = self->pressedId_ != 0;
    self->dragging_ = false;
    self->pressedId_ = 0;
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
