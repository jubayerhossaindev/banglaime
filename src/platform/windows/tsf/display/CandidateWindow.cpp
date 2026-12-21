// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF CandidateWindow (Copyright (C) 2026 Jayed Ahsan Saad)

#include "CandidateWindow.h"
#include "../../../../presentation/windows/Theme.h"
#include "Globals.h"
#include "com/ComPtr.h"

#include <algorithm>

namespace suborno::tsf {

namespace {
constexpr wchar_t kCandidateClassName[] = L"SubornoIMECandidateWindow";
// Matches ImeEngine::kMaxCandidates: number keys 1-6 select from the
// list, so nothing beyond the sixth entry may be shown or counted.
constexpr int kMaxVisibleCandidates = 6;
} // namespace

CandidateWindow &CandidateWindow::GetInstance() {
  static CandidateWindow instance;
  return instance;
}

void CandidateWindow::ApplySettings(const suborno::engine::SettingsState &settings) {
  const bool fontChanged = (useOsDefaultFont_ != settings.useOsDefaultBanglaFont);
  theme_ = settings.theme;
  orientation_ = settings.orientation;
  fixedHeight_ = settings.fixedHeight;
  useOsDefaultFont_ = settings.useOsDefaultBanglaFont;
  followMousePointer_ = settings.followMousePointer;
  showWindow_ = settings.showCandidateWindow;

  if (hwnd_) {
    if (fontChanged) {
      EnsureFontForDpi(currentDpi_);
    }
    if (!showWindow_) {
      Hide();
    } else if (visible_) {
      RecalculateSize();
      InvalidateRect(hwnd_, nullptr, FALSE);
    }
  }
}

BOOL CandidateWindow::Create(HWND parent) {
  if (hwnd_ != nullptr)
    return TRUE;

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(WNDCLASSEXW);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW | CS_IME;
  wc.lpfnWndProc = CandidateWindow::WndProc;
  wc.hInstance = g_dllInstance;
  wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kCandidateClassName;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kCandidateClassName,
                          L"Suborno Candidate List", WS_POPUP, 0, 0, width_, height_, parent,
                          nullptr, g_dllInstance, this);
  if (!hwnd_)
    return FALSE;

  currentDpi_ = GetDpiForWindow(hwnd_);
  if (currentDpi_ == 0)
    currentDpi_ = 96;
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
  const wchar_t *face = useOsDefaultFont_ ? L"Nirmala UI" : L"Segoe UI";
  font_ = CreateFontW(lfHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                      DEFAULT_PITCH | FF_DONTCARE, face);
}

int CandidateWindow::ItemHeightForDpi(UINT dpi) const noexcept {
  return MulDiv(28, static_cast<int>(dpi), 96);
}

void CandidateWindow::OnDpiChanged(UINT newDpi) {
  if (newDpi == 0 || newDpi == currentDpi_)
    return;
  currentDpi_ = newDpi;
  EnsureFontForDpi(currentDpi_);
  if (visible_) {
    RecalculateSize();
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void CandidateWindow::Show() {
  if (!showWindow_ || candidates_.empty()) {
    Hide();
    return;
  }
  if (!hwnd_ && !Create())
    return;

  const UINT dpi = GetDpiForWindow(hwnd_);
  if (dpi != 0 && dpi != currentDpi_) {
    OnDpiChanged(dpi);
  }
  RecalculateSize();
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  InvalidateRect(hwnd_, nullptr, FALSE);
  visible_ = true;
  NotifyWinEvent(EVENT_OBJECT_SHOW, hwnd_, OBJID_CLIENT, CHILDID_SELF);
  NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, hwnd_, OBJID_CLIENT, CHILDID_SELF);
  NotifyWinEvent(EVENT_OBJECT_FOCUS, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
}

void CandidateWindow::Hide() {
  hoveredIndex_ = -1;
  if (hwnd_ && visible_) {
    ShowWindow(hwnd_, SW_HIDE);
    visible_ = false;
    NotifyWinEvent(EVENT_OBJECT_HIDE, hwnd_, OBJID_CLIENT, CHILDID_SELF);
  }
}

void CandidateWindow::SetCandidates(const std::vector<std::wstring> &candidates) {
  const bool wasVisible = visible_;
  candidates_ = candidates;
  if (candidates_.size() > static_cast<size_t>(kMaxVisibleCandidates)) {
    candidates_.resize(static_cast<size_t>(kMaxVisibleCandidates));
  }
  selectedIndex_ = 0;
  hoveredIndex_ = -1;
  if (!showWindow_ || candidates_.empty()) {
    Hide();
    return;
  }
  // Keep the accessible name (the window text UIA exposes for this
  // custom-drawn list) in sync with the current candidates, so the
  // list contents are available to assistive technology even though
  // the items have no child windows of their own.
  if (!hwnd_) {
    Create();
  }
  if (hwnd_) {
    std::wstring accessibleName = L"Suborno Candidate List:";
    for (size_t i = 0; i < candidates_.size(); ++i) {
      accessibleName += L" " + std::to_wstring(i + 1) + L". " + candidates_[i];
      if (i + 1 < candidates_.size()) {
        accessibleName += L",";
      }
    }
    SetWindowTextW(hwnd_, accessibleName.c_str());
  }
  Show();
  if (wasVisible && hwnd_) {
    // The list changed in place rather than appearing: tell MSAA/UIA
    // clients to re-read the children and the reset selection.
    NotifyWinEvent(EVENT_OBJECT_REORDER, hwnd_, OBJID_CLIENT, CHILDID_SELF);
    NotifyWinEvent(EVENT_OBJECT_SELECTION, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
  }
}

void CandidateWindow::ClearCandidates() {
  candidates_.clear();
  itemRects_.clear();
  selectedIndex_ = 0;
  hoveredIndex_ = -1;
  if (hwnd_) {
    SetWindowTextW(hwnd_, L"Suborno Candidate List");
  }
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
  if (candidates_.empty())
    return;
  selectedIndex_ = (selectedIndex_ + 1) % static_cast<int>(candidates_.size());
  if (hwnd_ && visible_) {
    InvalidateRect(hwnd_, nullptr, FALSE);
    NotifyWinEvent(EVENT_OBJECT_SELECTION, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
  }
}

void CandidateWindow::SelectPrev() {
  if (candidates_.empty())
    return;
  const int n = static_cast<int>(candidates_.size());
  selectedIndex_ = (selectedIndex_ - 1 + n) % n;
  if (hwnd_ && visible_) {
    InvalidateRect(hwnd_, nullptr, FALSE);
    NotifyWinEvent(EVENT_OBJECT_SELECTION, hwnd_, OBJID_CLIENT, selectedIndex_ + 1);
  }
}

void CandidateWindow::MoveToComposition(TfEditCookie ec, ITfContext *pContext,
                                        ITfComposition *pComposition) {
  if (!hwnd_)
    return;

  RECT rcRange{};
  BOOL foundPos = FALSE;

  if (pContext && pComposition) {
    com::ComPtr<ITfRange> pRangeComp;
    if (SUCCEEDED(pComposition->GetRange(pRangeComp.put())) && pRangeComp) {
      com::ComPtr<ITfContextView> pView;
      if (SUCCEEDED(pContext->GetActiveView(pView.put())) && pView) {
        BOOL clipped = FALSE;
        if (SUCCEEDED(pView->GetTextExt(ec, pRangeComp.get(), &rcRange, &clipped)) &&
            (rcRange.left != 0 || rcRange.bottom != 0)) {
          foundPos = TRUE;
        }
      }
    }
  }

  if (!foundPos && pContext) {
    com::ComPtr<ITfContextView> pView;
    if (SUCCEEDED(pContext->GetActiveView(pView.put())) && pView) {
      TF_SELECTION sel{};
      ULONG fetched = 0;
      if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched))) {
        // TF_SELECTION hands over an owned range reference; adopt it
        // unconditionally so it is Released exactly once on every path out
        // of this block, including a success that fetched no selection but
        // still returned a range.
        com::ComPtr<ITfRange> selRange = com::ComPtr<ITfRange>::adopt(sel.range);
        sel.range = nullptr;
        if (fetched > 0 && selRange) {
          BOOL clipped = FALSE;
          if (SUCCEEDED(pView->GetTextExt(ec, selRange.get(), &rcRange, &clipped)) &&
              (rcRange.left != 0 || rcRange.bottom != 0)) {
            foundPos = TRUE;
          }
        }
      }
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
    if (followMousePointer_) {
      POINT ptCursor{};
      GetCursorPos(&ptCursor);
      rcRange = {ptCursor.x, ptCursor.y, ptCursor.x + 2, ptCursor.y + 20};
    } else {
      RECT wa{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
      SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
      rcRange = {wa.left + 40, wa.top + 80, wa.left + 42, wa.top + 100};
    }
  }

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
  posX = std::max<LONG>(workArea.left, static_cast<LONG>(posX));
  posY = std::max<LONG>(workArea.top, static_cast<LONG>(posY));

  SetWindowPos(hwnd_, HWND_TOPMOST, posX, posY, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void CandidateWindow::RecalculateSize() {
  if (!hwnd_ || candidates_.empty())
    return;
  HDC hdc = GetDC(hwnd_);
  if (!hdc) {
    return;
  }
  HGDIOBJ oldFont = font_ ? SelectObject(hdc, font_) : nullptr;

  const int count = std::min(static_cast<int>(candidates_.size()), kMaxVisibleCandidates);
  const int itemH = ItemHeightForDpi(currentDpi_);
  const int margin = MulDiv(5, static_cast<int>(currentDpi_), 96);
  const int textPad = MulDiv(10, static_cast<int>(currentDpi_), 96);
  itemRects_.clear();

  if (orientation_ == suborno::engine::CandidateOrientation::Horizontal) {
    int x = margin;
    const int gap = MulDiv(4, static_cast<int>(currentDpi_), 96);
    for (int i = 0; i < count; ++i) {
      const std::wstring label =
          std::to_wstring(i + 1) + L". " + candidates_[static_cast<size_t>(i)];
      SIZE sz{};
      GetTextExtentPoint32W(hdc, label.c_str(), static_cast<int>(label.length()), &sz);
      const int itemW = static_cast<int>(sz.cx) + textPad * 2;
      itemRects_.push_back({x, margin, x + itemW, margin + itemH});
      x += itemW + gap;
    }
    width_ = std::max(MulDiv(120, static_cast<int>(currentDpi_), 96), x - gap + margin);
    height_ = itemH + margin * 2;
  } else {
    const int minWidth = MulDiv(168, static_cast<int>(currentDpi_), 96);
    int maxTextWidth = minWidth - textPad * 2 - margin * 2;
    for (int i = 0; i < count; ++i) {
      const std::wstring label =
          std::to_wstring(i + 1) + L". " + candidates_[static_cast<size_t>(i)];
      SIZE sz{};
      GetTextExtentPoint32W(hdc, label.c_str(), static_cast<int>(label.length()), &sz);
      maxTextWidth = std::max(maxTextWidth, static_cast<int>(sz.cx));
    }
    width_ = std::max(minWidth, maxTextWidth + textPad * 2 + margin * 2);
    const int contentRows = fixedHeight_ ? std::max(count, 4) : count;
    height_ = contentRows * itemH + margin * 2;

    int y = margin;
    for (int i = 0; i < count; ++i) {
      itemRects_.push_back({margin, y, width_ - margin, y + itemH});
      y += itemH;
    }
  }

  if (oldFont && oldFont != HGDI_ERROR) {
    SelectObject(hdc, oldFont);
  }
  ReleaseDC(hwnd_, hdc);

  // With up to six candidates a horizontal list (or one long vertical
  // entry) can exceed the monitor work area. Cap the width to the work
  // area; item text is drawn with an ellipsis when it does not fit.
  // Height needs no cap: six rows at the item height always fit.
  HMONITOR hMon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  if (hMon && GetMonitorInfoW(hMon, &mi)) {
    const int maxWidth = static_cast<int>(mi.rcWork.right - mi.rcWork.left) - margin * 2;
    if (maxWidth > 0 && width_ > maxWidth) {
      width_ = maxWidth;
      for (RECT &itemRect : itemRects_) {
        itemRect.right = std::min<LONG>(itemRect.right, width_ - margin);
      }
    }
  }

  SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, width_, height_, SWP_NOMOVE | SWP_NOACTIVATE);
  const int r = MulDiv(8, static_cast<int>(currentDpi_), 96);
  HRGN rgn = CreateRoundRectRgn(0, 0, width_ + 1, height_ + 1, r, r);
  if (rgn && !SetWindowRgn(hwnd_, rgn, TRUE)) {
    // SetWindowRgn takes ownership only when it succeeds. Delete the HRGN
    // ourselves on failure to avoid one leaked GDI object per resize.
    DeleteObject(rgn);
  }
}

int CandidateWindow::HitTest(int x, int y) const noexcept {
  POINT pt{x, y};
  for (size_t i = 0; i < itemRects_.size(); ++i) {
    if (PtInRect(&itemRects_[i], pt)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void CandidateWindow::OnPaint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC hdcScreen = BeginPaint(hwnd, &ps);

  RECT rcClient{};
  GetClientRect(hwnd, &rcClient);
  const int w = rcClient.right - rcClient.left;
  const int h = rcClient.bottom - rcClient.top;

  HDC hdc = CreateCompatibleDC(hdcScreen);
  if (!hdc) {
    EndPaint(hwnd, &ps);
    return;
  }

  HBITMAP bmp = CreateCompatibleBitmap(hdcScreen, std::max(1, w), std::max(1, h));
  if (!bmp) {
    DeleteDC(hdc);
    EndPaint(hwnd, &ps);
    return;
  }

  HGDIOBJ oldBmp = SelectObject(hdc, bmp);
  if (!oldBmp || oldBmp == HGDI_ERROR) {
    DeleteObject(bmp);
    DeleteDC(hdc);
    EndPaint(hwnd, &ps);
    return;
  }

  const ThemePalette &pal = GetThemePalette(theme_);

  HBRUSH bgBrush = CreateSolidBrush(pal.windowBg);
  if (bgBrush) {
    FillRect(hdc, &rcClient, bgBrush);
    DeleteObject(bgBrush);
  } else {
    FillRect(hdc, &rcClient, GetSysColorBrush(COLOR_WINDOW));
  }

  const int outerRadius = MulDiv(8, static_cast<int>(currentDpi_), 96);
  HPEN borderPen = CreatePen(PS_SOLID, 1, pal.border);
  if (borderPen) {
    HGDIOBJ oldPen = SelectObject(hdc, borderPen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    RoundRect(hdc, rcClient.left, rcClient.top, rcClient.right, rcClient.bottom, outerRadius,
              outerRadius);
    if (oldPen && oldPen != HGDI_ERROR) {
      SelectObject(hdc, oldPen);
    }
    if (oldBrush && oldBrush != HGDI_ERROR) {
      SelectObject(hdc, oldBrush);
    }
    DeleteObject(borderPen);
  }

  const int textPad = MulDiv(10, static_cast<int>(currentDpi_), 96);
  const int itemRadius = MulDiv(6, static_cast<int>(currentDpi_), 96);
  SetBkMode(hdc, TRANSPARENT);
  HGDIOBJ oldFont = font_ ? SelectObject(hdc, font_) : nullptr;

  const int count =
      std::min(static_cast<int>(candidates_.size()), static_cast<int>(itemRects_.size()));
  for (int i = 0; i < count; ++i) {
    const RECT &rcItem = itemRects_[static_cast<size_t>(i)];
    const bool isSelected = (i == selectedIndex_);
    const bool isHovered = (i == hoveredIndex_);
    if (isSelected || isHovered) {
      const COLORREF fillCol = isSelected ? pal.accent : pal.surfaceHover;
      HBRUSH hlBrush = CreateSolidBrush(fillCol);
      if (hlBrush) {
        HGDIOBJ oldHighlightPen = SelectObject(hdc, GetStockObject(NULL_PEN));
        HGDIOBJ oldHighlightBrush = SelectObject(hdc, hlBrush);
        RoundRect(hdc, rcItem.left, rcItem.top, rcItem.right + 1, rcItem.bottom + 1, itemRadius,
                  itemRadius);
        if (oldHighlightPen && oldHighlightPen != HGDI_ERROR) {
          SelectObject(hdc, oldHighlightPen);
        }
        if (oldHighlightBrush && oldHighlightBrush != HGDI_ERROR) {
          SelectObject(hdc, oldHighlightBrush);
        }
        DeleteObject(hlBrush);
      }
    }

    const std::wstring label = std::to_wstring(i + 1) + L". " + candidates_[static_cast<size_t>(i)];
    SetTextColor(hdc, isSelected ? pal.accentText : pal.textPrimary);
    RECT rcText{rcItem.left + textPad, rcItem.top, rcItem.right - textPad, rcItem.bottom};
    DrawTextW(hdc, label.c_str(), -1, &rcText,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
  }

  if (oldFont && oldFont != HGDI_ERROR) {
    SelectObject(hdc, oldFont);
  }
  BitBlt(hdcScreen, 0, 0, w, h, hdc, 0, 0, SRCCOPY);
  SelectObject(hdc, oldBmp);
  DeleteObject(bmp);
  DeleteDC(hdc);
  EndPaint(hwnd, &ps);
}

LRESULT CALLBACK CandidateWindow::WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
  CandidateWindow *pThis = nullptr;
  if (uMsg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    pThis = static_cast<CandidateWindow *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
  } else {
    pThis = reinterpret_cast<CandidateWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }

  switch (uMsg) {
  case WM_PAINT:
    if (pThis)
      pThis->OnPaint(hwnd);
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_DPICHANGED:
    if (pThis)
      pThis->OnDpiChanged(HIWORD(wParam));
    return 0;
  case WM_MOUSEMOVE:
    if (pThis) {
      const int xPos = static_cast<short>(LOWORD(lParam));
      const int yPos = static_cast<short>(HIWORD(lParam));
      const int idx = pThis->HitTest(xPos, yPos);
      if (idx != pThis->hoveredIndex_) {
        pThis->hoveredIndex_ = idx;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&tme);
    }
    return 0;
  case WM_MOUSELEAVE:
    if (pThis && pThis->hoveredIndex_ != -1) {
      pThis->hoveredIndex_ = -1;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONUP:
    if (pThis && pThis->onSelect_) {
      const int xPos = static_cast<short>(LOWORD(lParam));
      const int yPos = static_cast<short>(HIWORD(lParam));
      const int idx = pThis->HitTest(xPos, yPos);
      if (idx >= 0 && idx < static_cast<int>(pThis->candidates_.size())) {
        pThis->onSelect_(static_cast<size_t>(idx));
      }
    }
    return 0;
  default:
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
  }
}

} // namespace suborno::tsf
