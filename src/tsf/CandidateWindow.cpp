// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF CandidateWindow (Copyright (C) 2026 Jayed Ahsan Saad)

#include "CandidateWindow.h"
#include "Globals.h"

#include <algorithm>

namespace suborno::tsf {

namespace {
constexpr wchar_t kCandidateClassName[] = L"SubornoIMECandidateWindow";
constexpr int kMaxVisibleCandidates = 9;
}  // namespace

CandidateWindow& CandidateWindow::GetInstance() {
  static CandidateWindow instance;
  return instance;
}

BOOL CandidateWindow::Create(HWND parent) {
  if (hwnd_ != nullptr) return TRUE;

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(WNDCLASSEXW);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW | CS_IME;
  wc.lpfnWndProc = CandidateWindow::WndProc;
  wc.hInstance = g_dllInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
  wc.lpszClassName = kCandidateClassName;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
      kCandidateClassName,
      L"Suborno Candidate List",
      WS_POPUP,
      0, 0, width_, height_,
      parent, nullptr, g_dllInstance, this);
  if (!hwnd_) return FALSE;

  currentDpi_ = GetDpiForWindow(hwnd_);
  if (currentDpi_ == 0) currentDpi_ = 96;
  EnsureFontForDpi(currentDpi_);
  return TRUE;
}

void CandidateWindow::Destroy() {
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (font_) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  visible_ = false;
}

void CandidateWindow::EnsureFontForDpi(UINT dpi) {
  if (font_) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  const int lfHeight = -MulDiv(11, static_cast<int>(dpi), 72);
  font_ = CreateFontW(lfHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

int CandidateWindow::ItemHeightForDpi(UINT dpi) const noexcept {
  return MulDiv(26, static_cast<int>(dpi), 96);
}

void CandidateWindow::OnDpiChanged(UINT newDpi) {
  if (newDpi == 0 || newDpi == currentDpi_) return;
  currentDpi_ = newDpi;
  EnsureFontForDpi(currentDpi_);
  if (visible_) {
    RecalculateSize();
    InvalidateRect(hwnd_, nullptr, TRUE);
  }
}

void CandidateWindow::Show() {
  if (!hwnd_ && !Create()) return;
  if (!candidates_.empty()) {
    const UINT dpi = GetDpiForWindow(hwnd_);
    if (dpi != 0 && dpi != currentDpi_) {
      OnDpiChanged(dpi);
    }
    RecalculateSize();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    InvalidateRect(hwnd_, nullptr, TRUE);
    visible_ = true;
    NotifyWinEvent(EVENT_OBJECT_SHOW, hwnd_, OBJID_CLIENT, CHILDID_SELF);
    NotifyWinEvent(EVENT_OBJECT_FOCUS, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
  }
}

void CandidateWindow::Hide() {
  if (hwnd_ && visible_) {
    ShowWindow(hwnd_, SW_HIDE);
    visible_ = false;
    NotifyWinEvent(EVENT_OBJECT_HIDE, hwnd_, OBJID_CLIENT, CHILDID_SELF);
  }
}

void CandidateWindow::SetCandidates(const std::vector<std::wstring>& candidates) {
  candidates_ = candidates;
  selectedIndex_ = 0;
  if (candidates_.empty()) {
    Hide();
  } else {
    Show();
  }
}

void CandidateWindow::ClearCandidates() {
  candidates_.clear();
  selectedIndex_ = 0;
  Hide();
}

void CandidateWindow::SetSelectedIndex(int index) {
  if (index >= 0 && index < static_cast<int>(candidates_.size())) {
    selectedIndex_ = index;
    if (hwnd_ && visible_) {
      InvalidateRect(hwnd_, nullptr, FALSE);
      NotifyWinEvent(EVENT_OBJECT_SELECTION, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
    }
  }
}

std::wstring CandidateWindow::GetCandidate(size_t index) const {
  return (index < candidates_.size()) ? candidates_[index] : L"";
}

void CandidateWindow::SelectNext() {
  if (candidates_.empty()) return;
  selectedIndex_ = (selectedIndex_ + 1) % static_cast<int>(candidates_.size());
  if (hwnd_ && visible_) {
    InvalidateRect(hwnd_, nullptr, FALSE);
    NotifyWinEvent(EVENT_OBJECT_SELECTION, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
  }
}

void CandidateWindow::SelectPrev() {
  if (candidates_.empty()) return;
  const int n = static_cast<int>(candidates_.size());
  selectedIndex_ = (selectedIndex_ - 1 + n) % n;
  if (hwnd_ && visible_) {
    InvalidateRect(hwnd_, nullptr, FALSE);
    NotifyWinEvent(EVENT_OBJECT_SELECTION, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
  }
}

void CandidateWindow::MoveToComposition(TfEditCookie ec,
                                        ITfContext* pContext,
                                        ITfComposition* pComposition) {
  if (!hwnd_) return;

  RECT rcRange{};
  BOOL foundPos = FALSE;

  if (pContext && pComposition) {
    ITfRange* pRangeComp = nullptr;
    if (SUCCEEDED(pComposition->GetRange(&pRangeComp)) && pRangeComp) {
      ITfContextView* pView = nullptr;
      if (SUCCEEDED(pContext->GetActiveView(&pView)) && pView) {
        BOOL clipped = FALSE;
        if (SUCCEEDED(pView->GetTextExt(ec, pRangeComp, &rcRange, &clipped)) &&
            (rcRange.left != 0 || rcRange.bottom != 0)) {
          foundPos = TRUE;
        }
        pView->Release();
      }
      pRangeComp->Release();
    }
  }

  if (!foundPos && pContext) {
    ITfContextView* pView = nullptr;
    if (SUCCEEDED(pContext->GetActiveView(&pView)) && pView) {
      TF_SELECTION sel{};
      ULONG fetched = 0;
      if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) &&
          fetched > 0 && sel.range) {
        BOOL clipped = FALSE;
        if (SUCCEEDED(pView->GetTextExt(ec, sel.range, &rcRange, &clipped)) &&
            (rcRange.left != 0 || rcRange.bottom != 0)) {
          foundPos = TRUE;
        }
        sel.range->Release();
      }
      pView->Release();
    }
  }

  if (!foundPos) {
    GUITHREADINFO gti{};
    gti.cbSize = sizeof(GUITHREADINFO);
    if (GetGUIThreadInfo(0, &gti) && gti.hwndCaret) {
      POINT pt{gti.rcCaret.left, gti.rcCaret.bottom};
      ClientToScreen(gti.hwndCaret, &pt);
      rcRange = {pt.x, pt.y - 20, pt.x + 2, pt.y};
      foundPos = TRUE;
    }
  }

  if (!foundPos) {
    POINT ptCursor{};
    GetCursorPos(&ptCursor);
    rcRange = {ptCursor.x, ptCursor.y, ptCursor.x + 2, ptCursor.y + 20};
  }

  // Multi-monitor + Per-Monitor DPI clamping using MONITORINFO.rcWork
  HMONITOR hMon = MonitorFromRect(&rcRange, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  RECT workArea = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
  if (hMon && GetMonitorInfoW(hMon, &mi)) {
    workArea = mi.rcWork;
  }

  const int pad = MulDiv(4, static_cast<int>(currentDpi_), 96);
  int posX = rcRange.left + pad;
  int posY = rcRange.bottom + pad;

  if (posX + width_ > workArea.right) {
    posX = workArea.right - width_ - pad;
  }
  if (posY + height_ > workArea.bottom) {
    posY = rcRange.top - height_ - pad;
  }
  posX = std::max(workArea.left, posX);
  posY = std::max(workArea.top, posY);

  SetWindowPos(hwnd_, HWND_TOPMOST, posX, posY, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void CandidateWindow::RecalculateSize() {
  if (!hwnd_ || candidates_.empty()) return;
  HDC hdc = GetDC(hwnd_);
  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font_));

  const int minWidth = MulDiv(150, static_cast<int>(currentDpi_), 96);
  int maxTextWidth = minWidth - MulDiv(32, static_cast<int>(currentDpi_), 96);
  const int count = std::min(static_cast<int>(candidates_.size()), kMaxVisibleCandidates);

  for (int i = 0; i < count; ++i) {
    const std::wstring label = std::to_wstring(i + 1) + L". " + candidates_[static_cast<size_t>(i)];
    SIZE sz{};
    GetTextExtentPoint32W(hdc, label.c_str(), static_cast<int>(label.length()), &sz);
    maxTextWidth = std::max(maxTextWidth, static_cast<int>(sz.cx));
  }

  SelectObject(hdc, oldFont);
  ReleaseDC(hwnd_, hdc);

  const int padX = MulDiv(24, static_cast<int>(currentDpi_), 96);
  const int padY = MulDiv(8, static_cast<int>(currentDpi_), 96);
  const int itemH = ItemHeightForDpi(currentDpi_);

  width_ = std::max(minWidth, maxTextWidth + padX);
  height_ = count * itemH + padY;

  SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, width_, height_, SWP_NOMOVE | SWP_NOACTIVATE);
}

void CandidateWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC hdc = BeginPaint(hwnd, &ps);

  RECT rcClient{};
  GetClientRect(hwnd, &rcClient);

  HBRUSH bgBrush = CreateSolidBrush(RGB(250, 250, 252));
  FillRect(hdc, &rcClient, bgBrush);
  DeleteObject(bgBrush);

  HPEN borderPen = CreatePen(PS_SOLID, 1, RGB(205, 210, 220));
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, borderPen));
  HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(NULL_BRUSH)));
  Rectangle(hdc, rcClient.left, rcClient.top, rcClient.right, rcClient.bottom);
  SelectObject(hdc, oldPen);
  SelectObject(hdc, oldBrush);
  DeleteObject(borderPen);

  const int itemH = ItemHeightForDpi(currentDpi_);
  const int margin = MulDiv(4, static_cast<int>(currentDpi_), 96);
  const int textPad = MulDiv(8, static_cast<int>(currentDpi_), 96);
  int y = margin;

  SetBkMode(hdc, TRANSPARENT);
  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font_));

  const int count = std::min(static_cast<int>(candidates_.size()), kMaxVisibleCandidates);
  for (int i = 0; i < count; ++i) {
    RECT rcItem{margin, y, rcClient.right - margin, y + itemH};
    const bool isSelected = (i == selectedIndex_);
    if (isSelected) {
      HBRUSH hlBrush = CreateSolidBrush(RGB(15, 118, 110));
      FillRect(hdc, &rcItem, hlBrush);
      DeleteObject(hlBrush);
    }

    const std::wstring label = std::to_wstring(i + 1) + L". " + candidates_[static_cast<size_t>(i)];
    SetTextColor(hdc, isSelected ? RGB(255, 255, 255) : RGB(24, 24, 27));
    RECT rcText{rcItem.left + textPad, rcItem.top, rcItem.right - textPad, rcItem.bottom};
    DrawTextW(hdc, label.c_str(), -1, &rcText, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    y += itemH;
  }

  SelectObject(hdc, oldFont);
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK CandidateWindow::WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
  CandidateWindow* pThis = nullptr;
  if (uMsg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    pThis = static_cast<CandidateWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
  } else {
    pThis = reinterpret_cast<CandidateWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }

  switch (uMsg) {
    case WM_PAINT:
      if (pThis) pThis->OnPaint(hwnd);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_DPICHANGED:
      if (pThis) pThis->OnDpiChanged(HIWORD(wParam));
      return 0;
    case WM_LBUTTONUP:
      if (pThis && pThis->onSelect_) {
        const int yPos = static_cast<short>(HIWORD(lParam));
        const int margin = MulDiv(4, static_cast<int>(pThis->currentDpi_), 96);
        const int itemH = pThis->ItemHeightForDpi(pThis->currentDpi_);
        const int idx = (yPos - margin) / itemH;
        if (idx >= 0 && idx < static_cast<int>(pThis->candidates_.size())) {
          pThis->onSelect_(static_cast<size_t>(idx));
        }
      }
      return 0;
    default:
      return DefWindowProcW(hwnd, uMsg, wParam, lParam);
  }
}

}  // namespace suborno::tsf
