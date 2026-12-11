// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "OskWindow.h"
#include "ThemeDraw.h"
#include "../tsf/Globals.h"
#include "../tsf/SettingsStore.h"
#include "../tsf/Theme.h"

#include <algorithm>
#include <cctype>

namespace suborno::app {

namespace {

constexpr wchar_t kOskClassName[] = L"SubornoOnScreenKeyboard";

}  // namespace

std::vector<std::vector<OskWindow::KeyDef>> OskWindow::BuildKeyRows() {
  return {
      {
          {VK_OEM_3, '`', '~', nullptr, 100, false},
          {'1', '1', '!', nullptr, 100, false},
          {'2', '2', '@', nullptr, 100, false},
          {'3', '3', '#', nullptr, 100, false},
          {'4', '4', '$', nullptr, 100, false},
          {'5', '5', '%', nullptr, 100, false},
          {'6', '6', '^', nullptr, 100, false},
          {'7', '7', '&', nullptr, 100, false},
          {'8', '8', '*', nullptr, 100, false},
          {'9', '9', '(', nullptr, 100, false},
          {'0', '0', ')', nullptr, 100, false},
          {VK_OEM_MINUS, '-', '_', nullptr, 100, false},
          {VK_OEM_PLUS, '=', '+', nullptr, 100, false},
          {VK_BACK, 0, 0, L"Backspace", 150, true},
      },
      {
          {VK_TAB, 0, 0, L"Tab", 150, true},
          {'Q', 'q', 'Q', nullptr, 100, false},
          {'W', 'w', 'W', nullptr, 100, false},
          {'E', 'e', 'E', nullptr, 100, false},
          {'R', 'r', 'R', nullptr, 100, false},
          {'T', 't', 'T', nullptr, 100, false},
          {'Y', 'y', 'Y', nullptr, 100, false},
          {'U', 'u', 'U', nullptr, 100, false},
          {'I', 'i', 'I', nullptr, 100, false},
          {'O', 'o', 'O', nullptr, 100, false},
          {'P', 'p', 'P', nullptr, 100, false},
          {VK_OEM_4, '[', '{', nullptr, 100, false},
          {VK_OEM_6, ']', '}', nullptr, 100, false},
          {VK_OEM_5, '\\', '|', nullptr, 100, false},
      },
      {
          {VK_CAPITAL, 0, 0, L"Caps", 175, true},
          {'A', 'a', 'A', nullptr, 100, false},
          {'S', 's', 'S', nullptr, 100, false},
          {'D', 'd', 'D', nullptr, 100, false},
          {'F', 'f', 'F', nullptr, 100, false},
          {'G', 'g', 'G', nullptr, 100, false},
          {'H', 'h', 'H', nullptr, 100, false},
          {'J', 'j', 'J', nullptr, 100, false},
          {'K', 'k', 'K', nullptr, 100, false},
          {'L', 'l', 'L', nullptr, 100, false},
          {VK_OEM_1, ';', ':', nullptr, 100, false},
          {VK_OEM_7, '\'', '"', nullptr, 100, false},
          {VK_RETURN, 0, 0, L"Enter", 175, true},
      },
      {
          {VK_LSHIFT, 0, 0, L"Shift", 225, true},
          {'Z', 'z', 'Z', nullptr, 100, false},
          {'X', 'x', 'X', nullptr, 100, false},
          {'C', 'c', 'C', nullptr, 100, false},
          {'V', 'v', 'V', nullptr, 100, false},
          {'B', 'b', 'B', nullptr, 100, false},
          {'N', 'n', 'N', nullptr, 100, false},
          {'M', 'm', 'M', nullptr, 100, false},
          {VK_OEM_COMMA, ',', '<', nullptr, 100, false},
          {VK_OEM_PERIOD, '.', '>', nullptr, 100, false},
          {VK_OEM_2, '/', '?', nullptr, 100, false},
          {VK_RSHIFT, 0, 0, L"Shift", 225, true},
      },
      {
          {VK_LCONTROL, 0, 0, L"Ctrl", 150, true},
          {VK_SPACE, 0, 0, L"Space", 1150, true},
          {VK_RCONTROL, 0, 0, L"Ctrl", 150, true},
      },
  };
}

OskWindow::OskWindow(HINSTANCE hInst, IAppController* controller)
    : hInst_(hInst), controller_(controller), rows_(BuildKeyRows()) {}

OskWindow::~OskWindow() { Destroy(); }

void OskWindow::RebuildFonts() {
  if (fontTitle_) DeleteObject(fontTitle_);
  if (fontKey_) DeleteObject(fontKey_);
  if (fontBangla_) DeleteObject(fontBangla_);
  if (fontHint_) DeleteObject(fontHint_);
  const UINT effDpi = static_cast<UINT>(MulDiv(static_cast<int>(dpi_), scalePercent_, 100));
  fontTitle_ = draw::CreateUiFont(dpi_, 10, FW_NORMAL, L"Segoe UI");
  fontKey_ = draw::CreateUiFont(effDpi, 10, FW_NORMAL, L"Segoe UI");
  fontBangla_ = draw::CreateUiFont(effDpi, 11, FW_NORMAL, L"Nirmala UI");
  fontHint_ = draw::CreateUiFont(effDpi, 7, FW_NORMAL, L"Segoe UI");
}

void OskWindow::RebuildLayout() {
  auto s = [this](int px) {
    return MulDiv(draw::DpiScale(px, dpi_), scalePercent_, 100);
  };

  const int marginX = s(14);
  const int titleH = draw::DpiScale(36, dpi_);
  const int btnSz = draw::DpiScale(32, dpi_);

  const int rowH = s(38);
  const int rowGap = s(5);
  const int keyGap = s(4);
  const int unitW = s(44);
  const int rowsTotalW = MulDiv(1450, unitW, 100) + keyGap * 13;

  width_ = marginX * 2 + rowsTotalW;
  const int pillY = titleH + s(4);
  const int pillW = s(96);
  const int pillH = s(28);
  const int rowsStartY = pillY + pillH + s(8);
  height_ = rowsStartY + 5 * rowH + 4 * rowGap + s(14);

  rcBtnClose_ = {width_ - draw::DpiScale(8, dpi_) - btnSz, draw::DpiScale(4, dpi_),
                 width_ - draw::DpiScale(8, dpi_), draw::DpiScale(4, dpi_) + btnSz};
  rcBtnPlus_ = {rcBtnClose_.left - btnSz - 2, rcBtnClose_.top, rcBtnClose_.left - 2, rcBtnClose_.bottom};
  rcBtnMinus_ = {rcBtnPlus_.left - btnSz - 2, rcBtnClose_.top, rcBtnPlus_.left - 2, rcBtnClose_.bottom};

  rcBtnEng_ = {marginX, pillY, marginX + pillW, pillY + pillH};
  rcBtnBangla_ = {rcBtnEng_.right + s(6), pillY, rcBtnEng_.right + s(6) + pillW, pillY + pillH};

  keyBoxes_.clear();
  for (int r = 0; r < static_cast<int>(rows_.size()); ++r) {
    const auto& row = rows_[static_cast<size_t>(r)];
    const int y = rowsStartY + r * (rowH + rowGap);
    const int numGaps = static_cast<int>(row.size()) - 1;
    const int availW = rowsTotalW - numGaps * keyGap;
    int x = marginX;
    for (int c = 0; c < static_cast<int>(row.size()); ++c) {
      const int w = (c + 1 == static_cast<int>(row.size()))
                        ? (marginX + rowsTotalW - x)
                        : MulDiv(availW, row[static_cast<size_t>(c)].widthUnitsTimes100, 1450);
      keyBoxes_.push_back({{x, y, x + w, y + rowH}, r, c});
      x += w + keyGap;
    }
  }
}

void OskWindow::CaptureInputTargetFromForeground() {
  const HWND foregroundWindow = GetForegroundWindow();
  if (!foregroundWindow || foregroundWindow == hwnd_) return;

  DWORD foregroundProcessId = 0;
  const DWORD foregroundThreadId =
      GetWindowThreadProcessId(foregroundWindow, &foregroundProcessId);
  if (foregroundThreadId == 0 || foregroundProcessId == GetCurrentProcessId()) return;

  inputTargetWindow_ = foregroundWindow;
  inputFocusWindow_ = foregroundWindow;

  GUITHREADINFO threadInfo{};
  threadInfo.cbSize = sizeof(threadInfo);
  if (GetGUIThreadInfo(foregroundThreadId, &threadInfo) && threadInfo.hwndFocus &&
      (threadInfo.hwndFocus == foregroundWindow ||
       IsChild(foregroundWindow, threadInfo.hwndFocus))) {
    inputFocusWindow_ = threadInfo.hwndFocus;
  }
}

bool OskWindow::RestoreInputTargetFocus() {
  // The OSK is a no-activate topmost window. Preserve the last external editor
  // even when opening the tray menu temporarily changes the foreground window.
  CaptureInputTargetFromForeground();

  if (!inputTargetWindow_ || !IsWindow(inputTargetWindow_)) return false;

  DWORD targetProcessId = 0;
  const DWORD targetThreadId =
      GetWindowThreadProcessId(inputTargetWindow_, &targetProcessId);
  if (targetThreadId == 0 || targetProcessId == GetCurrentProcessId()) return false;

  if (GetForegroundWindow() != inputTargetWindow_ &&
      !SetForegroundWindow(inputTargetWindow_)) {
    OutputDebugStringW(
        L"Suborno OSK: Windows refused to restore the target editor as foreground.\\n");
    return false;
  }

  const bool validFocusWindow =
      inputFocusWindow_ && IsWindow(inputFocusWindow_) &&
      (inputFocusWindow_ == inputTargetWindow_ ||
       IsChild(inputTargetWindow_, inputFocusWindow_));
  if (validFocusWindow) {
    const DWORD currentThreadId = GetCurrentThreadId();
    const bool attached =
        currentThreadId != targetThreadId &&
        AttachThreadInput(currentThreadId, targetThreadId, TRUE) != FALSE;
    if (currentThreadId == targetThreadId || attached) {
      if (GetFocus() != inputFocusWindow_) {
        SetFocus(inputFocusWindow_);
      }
      if (attached) {
        AttachThreadInput(currentThreadId, targetThreadId, FALSE);
      }
    }
  }

  return GetForegroundWindow() == inputTargetWindow_;
}

void OskWindow::Show(HWND inputTargetWindow, HWND inputFocusWindow) {
  if (inputTargetWindow && IsWindow(inputTargetWindow)) {
    inputTargetWindow_ = inputTargetWindow;
    inputFocusWindow_ =
        inputFocusWindow && IsWindow(inputFocusWindow) ? inputFocusWindow : inputTargetWindow;
  } else {
    CaptureInputTargetFromForeground();
  }

  settings_ = suborno::tsf::SettingsStore::Load();
  const std::wstring dictPath = suborno::tsf::ResolveAssetPath(hInst_, L"dictionaries\\ac.json");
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

    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kOskClassName,
        L"Suborno On-Screen Keyboard",
        WS_POPUP,
        0, 0, width_, height_,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return;

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0) dpi_ = 96;
    RebuildFonts();
    RebuildLayout();

    RECT wa{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int x = wa.left + ((wa.right - wa.left - width_) / 2);
    const int y = wa.bottom - height_ - draw::DpiScale(28, dpi_);
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width_, height_, SWP_NOACTIVATE);
    draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(8, dpi_));
  } else {
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, width_, height_,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }

  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void OskWindow::Hide() {
  if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void OskWindow::Destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (fontTitle_) { DeleteObject(fontTitle_); fontTitle_ = nullptr; }
  if (fontKey_) { DeleteObject(fontKey_); fontKey_ = nullptr; }
  if (fontBangla_) { DeleteObject(fontBangla_); fontBangla_ = nullptr; }
  if (fontHint_) { DeleteObject(fontHint_); fontHint_ = nullptr; }
}

void OskWindow::UpdateFromSettings(const suborno::engine::SettingsState& st) {
  settings_ = st;
  previewEngine_.SetSettings(st);
  if (hwnd_ && IsWindowVisible(hwnd_)) {
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void OskWindow::OnDpiChanged(UINT newDpi) {
  if (newDpi == 0 || newDpi == dpi_) return;
  dpi_ = newDpi;
  RebuildFonts();
  RebuildLayout();
  SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, width_, height_, SWP_NOMOVE | SWP_NOACTIVATE);
  draw::ApplyRoundedWindowRegion(hwnd_, draw::DpiScale(8, dpi_));
  InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring OskWindow::ComputeKeyLegend(const KeyDef& kd) const {
  if (kd.specialLabel) return kd.specialLabel;
  const bool shifted = shiftSticky_ ^ (capsActive_ && !settings_.ignoreCapsLock &&
                                       std::isalpha(static_cast<unsigned char>(kd.lowerChar)));
  const char ch = (shiftSticky_ || (capsActive_ && std::isalpha(static_cast<unsigned char>(kd.lowerChar))))
                      ? kd.upperChar
                      : kd.lowerChar;
  const char activeCh = shifted ? kd.upperChar : kd.lowerChar;
  if (!settings_.imeEnabled) {
    return std::wstring(1, static_cast<wchar_t>(activeCh));
  }
  const std::string utf8 = previewEngine_.ConvertString(std::string(1, ch), false);
  const std::wstring w = draw::Utf8ToWide(utf8);
  return w.empty() ? std::wstring(1, static_cast<wchar_t>(ch)) : w;
}

void OskWindow::SendVirtualKeyClick(const KeyDef& kd) {
  if (kd.vk == VK_LSHIFT || kd.vk == VK_RSHIFT) {
    shiftSticky_ = !shiftSticky_;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }
  if (kd.vk == VK_CAPITAL) {
    if (!RestoreInputTargetFocus()) {
      OutputDebugStringW(L"Suborno OSK: Caps Lock click has no valid focused editor target.\\n");
      return;
    }
    capsActive_ = !capsActive_;
    INPUT in[2]{};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_CAPITAL;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = VK_CAPITAL;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    const UINT sent = SendInput(2, in, sizeof(INPUT));
    if (sent != ARRAYSIZE(in)) {
      OutputDebugStringW(L"Suborno OSK: Caps Lock SendInput did not inject both key events.\\n");
    }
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

  if (!RestoreInputTargetFocus()) {
    OutputDebugStringW(L"Suborno OSK: key click has no valid focused editor target.\\n");
    return;
  }

  if (shiftSticky_) pushKey(VK_SHIFT, 0);
  if (ctrlSticky_) pushKey(VK_CONTROL, 0);
  pushKey(kd.vk, 0);
  pushKey(kd.vk, KEYEVENTF_KEYUP);
  if (ctrlSticky_) pushKey(VK_CONTROL, KEYEVENTF_KEYUP);
  if (shiftSticky_) pushKey(VK_SHIFT, KEYEVENTF_KEYUP);

  const UINT sent = SendInput(static_cast<UINT>(seq.size()), seq.data(), sizeof(INPUT));
  if (sent != seq.size()) {
    OutputDebugStringW(L"Suborno OSK: SendInput did not inject the complete key sequence. "
                       L"Check target integrity level and keyboard focus.\\n");
  }
  if (shiftSticky_ || ctrlSticky_) {
    shiftSticky_ = false;
    ctrlSticky_ = false;
    InvalidateRect(hwnd_, nullptr, FALSE);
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
    const auto& pal = suborno::tsf::GetThemePalette(settings_.theme);

    draw::FillRoundRect(hdc, rc, draw::DpiScale(8, dpi_), pal.windowBg, pal.border, 1);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, pal.textPrimary);
    HFONT oldF = static_cast<HFONT>(SelectObject(hdc, fontTitle_));
    RECT titleRc{draw::DpiScale(14, dpi_), draw::DpiScale(4, dpi_),
                 rcBtnMinus_.left - 8, draw::DpiScale(36, dpi_)};
    DrawTextW(hdc, L"Suborno On-Screen Keyboard", -1, &titleRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // -, +, X buttons
    auto drawSysBtn = [&](const RECT& br, int id, int kind) {
      if (hoverButtonId_ == id) {
        draw::FillRoundRect(hdc, br, 4, pal.surfaceHover, pal.surfaceHover, 0);
      }
      RECT ir = br;
      InflateRect(&ir, -draw::DpiScale(9, dpi_), -draw::DpiScale(9, dpi_));
      if (kind == 0) draw::DrawMinusIcon(hdc, ir, pal.textPrimary);
      else if (kind == 1) draw::DrawPlusIcon(hdc, ir, pal.textPrimary);
      else draw::DrawCrossIcon(hdc, ir, pal.textPrimary);
    };
    drawSysBtn(rcBtnMinus_, -1, 0);
    drawSysBtn(rcBtnPlus_, -2, 1);
    drawSysBtn(rcBtnClose_, -3, 2);

    // ENG / বাংলা pills matching Screenshot 14
    auto drawModePill = [&](const RECT& pr, const wchar_t* lbl, bool active, bool hov) {
      const COLORREF bg = active ? pal.surfaceActive : (hov ? pal.surfaceHover : pal.surfaceBg);
      const COLORREF bd = active ? pal.border : pal.subtleBorder;
      draw::FillRoundRect(hdc, pr, draw::DpiScale(5, dpi_), bg, bd, 1);
      SetTextColor(hdc, pal.textPrimary);
      RECT tr = pr;
      DrawTextW(hdc, lbl, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    };
    drawModePill(rcBtnEng_, L"ENG", !settings_.imeEnabled, hoverButtonId_ == -4);
    SelectObject(hdc, fontBangla_);
    drawModePill(rcBtnBangla_, L"\u09AC\u09BE\u0982\u09B2\u09BE", settings_.imeEnabled, hoverButtonId_ == -5);

    // Key Grid
    const int rad = draw::DpiScale(5, dpi_);
    for (size_t i = 0; i < keyBoxes_.size(); ++i) {
      const auto& kb = keyBoxes_[i];
      const auto& kd = rows_[static_cast<size_t>(kb.row)][static_cast<size_t>(kb.col)];
      const bool activeMod =
          ((kd.vk == VK_LSHIFT || kd.vk == VK_RSHIFT) && shiftSticky_) ||
          (kd.vk == VK_CAPITAL && capsActive_) ||
          ((kd.vk == VK_LCONTROL || kd.vk == VK_RCONTROL) && ctrlSticky_);
      const bool hovered = (hoverButtonId_ == static_cast<int>(100 + i));
      const bool pressed = (pressedKeyBox_ == static_cast<int>(i));

      const COLORREF bg = pressed ? pal.accent
                                  : (activeMod ? pal.surfaceActive
                                               : (hovered ? pal.surfaceHover : pal.surfaceBg));
      const COLORREF fg = pressed ? pal.accentText : pal.textPrimary;
      draw::FillRoundRect(hdc, kb.rc, rad, bg, pal.border, 1);

      const std::wstring legend = ComputeKeyLegend(kd);
      SetTextColor(hdc, fg);
      SelectObject(hdc, (settings_.imeEnabled && !kd.specialLabel) ? fontBangla_ : fontKey_);
      RECT tr = kb.rc;
      DrawTextW(hdc, legend.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

      // Tiny Roman key hint in top-left corner when Bangla mode is active
      if (settings_.imeEnabled && kd.lowerChar != 0 && !kd.specialLabel) {
        SelectObject(hdc, fontHint_);
        SetTextColor(hdc, pal.textSecondary);
        RECT hrc{kb.rc.left + 4, kb.rc.top + 2, kb.rc.right - 2, kb.rc.top + 14};
        const wchar_t hch = static_cast<wchar_t>(shiftSticky_ ? kd.upperChar : kd.lowerChar);
        DrawTextW(hdc, &hch, 1, &hrc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
      }
    }

    SelectObject(hdc, oldF);
  }
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK OskWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  OskWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    self = static_cast<OskWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<OskWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_ERASEBKGND:
      return 1;
    case WM_DPICHANGED:
      self->OnDpiChanged(HIWORD(wParam));
      return 0;
    case WM_MOUSEMOVE: {
      if (self->dragging_) {
        POINT cur{};
        GetCursorPos(&cur);
        SetWindowPos(hwnd, HWND_TOPMOST,
                     self->dragStartWin_.x + (cur.x - self->dragStartCursor_.x),
                     self->dragStartWin_.y + (cur.y - self->dragStartCursor_.y),
                     0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
      }
      POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      int newHover = 0;
      if (PtInRect(&self->rcBtnMinus_, pt)) newHover = -1;
      else if (PtInRect(&self->rcBtnPlus_, pt)) newHover = -2;
      else if (PtInRect(&self->rcBtnClose_, pt)) newHover = -3;
      else if (PtInRect(&self->rcBtnEng_, pt)) newHover = -4;
      else if (PtInRect(&self->rcBtnBangla_, pt)) newHover = -5;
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
      TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&tme);
      return 0;
    }
    case WM_MOUSELEAVE:
      if (self->hoverButtonId_ != 0) {
        self->hoverButtonId_ = 0;
        self->pressedKeyBox_ = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_LBUTTONDOWN: {
      POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      if (PtInRect(&self->rcBtnMinus_, pt)) {
        self->scalePercent_ = std::max(85, self->scalePercent_ - 15);
        self->RebuildFonts();
        self->RebuildLayout();
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, self->width_, self->height_, SWP_NOMOVE | SWP_NOACTIVATE);
        draw::ApplyRoundedWindowRegion(hwnd, draw::DpiScale(8, self->dpi_));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
      }
      if (PtInRect(&self->rcBtnPlus_, pt)) {
        self->scalePercent_ = std::min(130, self->scalePercent_ + 15);
        self->RebuildFonts();
        self->RebuildLayout();
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, self->width_, self->height_, SWP_NOMOVE | SWP_NOACTIVATE);
        draw::ApplyRoundedWindowRegion(hwnd, draw::DpiScale(8, self->dpi_));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
      }
      if (PtInRect(&self->rcBtnClose_, pt)) {
        self->Hide();
        return 0;
      }
      if (PtInRect(&self->rcBtnEng_, pt)) {
        if (self->settings_.imeEnabled && self->controller_) {
          self->controller_->ToggleImeEnabled();
        }
        return 0;
      }
      if (PtInRect(&self->rcBtnBangla_, pt)) {
        if (!self->settings_.imeEnabled && self->controller_) {
          self->controller_->ToggleImeEnabled();
        }
        return 0;
      }
      for (size_t i = 0; i < self->keyBoxes_.size(); ++i) {
        if (PtInRect(&self->keyBoxes_[i].rc, pt)) {
          self->pressedKeyBox_ = static_cast<int>(i);
          InvalidateRect(hwnd, nullptr, FALSE);
          const auto& kb = self->keyBoxes_[i];
          self->SendVirtualKeyClick(self->rows_[static_cast<size_t>(kb.row)][static_cast<size_t>(kb.col)]);
          return 0;
        }
      }
      if (pt.y <= draw::DpiScale(38, self->dpi_)) {
        self->dragging_ = true;
        GetCursorPos(&self->dragStartCursor_);
        RECT wr{};
        GetWindowRect(hwnd, &wr);
        self->dragStartWin_ = {wr.left, wr.top};
        SetCapture(hwnd);
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (self->dragging_) {
        ReleaseCapture();
        self->dragging_ = false;
      }
      if (self->pressedKeyBox_ != -1) {
        self->pressedKeyBox_ = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    case WM_PAINT:
      self->OnPaint(hwnd);
      return 0;
    default:
      return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
}

}  // namespace suborno::app
