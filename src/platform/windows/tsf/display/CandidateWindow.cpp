// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room implementation from the Suborno candidate-list behaviour
// contract and Microsoft Win32/TSF documentation.

#include "CandidateWindow.h"

#include "../../Theme.h"
#include "Globals.h"
#include "com/ComPtr.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace suborno::tsf {
namespace {

// Number keys 1..6 pick an entry, so the list never shows more.
constexpr size_t kMaxEntries = 6;
constexpr wchar_t kClassName[] = L"SubornoIMECandidateWindow";
constexpr wchar_t kBaseTitle[] = L"Suborno Candidate List";

// Scale a 96-DPI design value to the window's current DPI.
int Scale(int designValue, UINT dpi) noexcept {
  return MulDiv(designValue, static_cast<int>(dpi), 96);
}

std::wstring LabelFor(size_t index, const std::wstring &text) {
  return std::to_wstring(index + 1) + L". " + text;
}

// Minimal RAII owners so every GDI object is released on all paths.
struct GdiDeleter {
  void operator()(HGDIOBJ object) const noexcept {
    if (object != nullptr) {
      DeleteObject(object);
    }
  }
};
using GdiPtr = std::unique_ptr<std::remove_pointer_t<HGDIOBJ>, GdiDeleter>;

struct DcDeleter {
  void operator()(HDC dc) const noexcept {
    if (dc != nullptr) {
      DeleteDC(dc);
    }
  }
};
using DcPtr = std::unique_ptr<std::remove_pointer_t<HDC>, DcDeleter>;

// Selects an object into a DC and restores the previous one on scope exit.
class ScopedSelect {
public:
  ScopedSelect(HDC dc, HGDIOBJ object) noexcept : dc_(dc), previous_(nullptr) {
    if (dc_ != nullptr && object != nullptr) {
      previous_ = SelectObject(dc_, object);
      if (previous_ == HGDI_ERROR) {
        previous_ = nullptr;
      }
    }
  }
  ~ScopedSelect() {
    if (previous_ != nullptr) {
      SelectObject(dc_, previous_);
    }
  }
  ScopedSelect(const ScopedSelect &) = delete;
  ScopedSelect &operator=(const ScopedSelect &) = delete;

private:
  HDC dc_;
  HGDIOBJ previous_;
};

RECT WorkAreaForRect(const RECT &anchor) noexcept {
  RECT work{.left = 0,
            .top = 0,
            .right = GetSystemMetrics(SM_CXSCREEN),
            .bottom = GetSystemMetrics(SM_CYSCREEN)};
  if (const HMONITOR monitor = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST)) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
      work = info.rcWork;
    }
  }
  return work;
}

// Ask TSF where the given range is rendered on screen.
bool RangeScreenRect(TfEditCookie cookie, ITfContext *context, ITfRange *range,
                     RECT &out) noexcept {
  if (context == nullptr || range == nullptr) {
    return false;
  }
  com::ComPtr<ITfContextView> view;
  if (FAILED(context->GetActiveView(view.put())) || !view) {
    return false;
  }
  BOOL clipped = FALSE;
  if (FAILED(view->GetTextExt(cookie, range, &out, &clipped))) {
    return false;
  }
  return out.left != 0 || out.bottom != 0;
}

} // namespace

CandidateWindow &CandidateWindow::GetInstance() {
  static CandidateWindow instance;
  return instance;
}

void CandidateWindow::ApplySettings(const suborno::engine::SettingsState &settings) {
  const bool fontChoiceChanged = osFont_ != settings.useOsDefaultBanglaFont;
  theme_ = settings.theme;
  orientation_ = settings.orientation;
  fixedHeight_ = settings.fixedHeight;
  osFont_ = settings.useOsDefaultBanglaFont;
  followPointer_ = settings.followMousePointer;
  enabled_ = settings.showCandidateWindow;

  if (window_ == nullptr) {
    return;
  }
  if (fontChoiceChanged) {
    RebuildFont();
  }
  if (!enabled_) {
    Hide();
  } else if (shown_) {
    LayoutEntries();
    Refresh();
  }
}

BOOL CandidateWindow::Create(HWND parent) {
  if (window_ != nullptr) {
    return TRUE;
  }
  WNDCLASSEXW windowClass{};
  windowClass.cbSize = sizeof(windowClass);
  windowClass.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW | CS_IME;
  windowClass.lpfnWndProc = &CandidateWindow::WindowProcedure;
  windowClass.hInstance = g_dllInstance;
  windowClass.hCursor = LoadCursorW(nullptr, IDC_HAND);
  windowClass.lpszClassName = kClassName;
  RegisterClassExW(&windowClass);

  window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClassName,
                            kBaseTitle, WS_POPUP, 0, 0, popupWidth_, popupHeight_, parent, nullptr,
                            g_dllInstance, this);
  if (window_ == nullptr) {
    return FALSE;
  }
  const UINT dpi = GetDpiForWindow(window_);
  dpi_ = dpi == 0 ? 96 : dpi;
  RebuildFont();
  return TRUE;
}

void CandidateWindow::Destroy() {
  if (window_ != nullptr) {
    DestroyWindow(window_);
    window_ = nullptr;
  }
  if (font_ != nullptr) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  shown_ = false;
}

namespace {
// Bangla candidate font chain: bundled Noto Sans Bengali first, then the
// Windows built-in Nirmala UI. Checked once per process.
const wchar_t *BanglaCandidateFace() {
  static const wchar_t *face = []() -> const wchar_t * {
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    StringCchCopyW(lf.lfFaceName, ARRAYSIZE(lf.lfFaceName), L"Noto Sans Bengali");
    bool found = false;
    HDC dc = GetDC(nullptr);
    if (dc != nullptr) {
      EnumFontFamiliesExW(
          dc, &lf,
          [](const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM param) -> int {
            *reinterpret_cast<bool *>(param) = true;
            return 0;
          },
          reinterpret_cast<LPARAM>(&found), 0);
      ReleaseDC(nullptr, dc);
    }
    return found ? L"Noto Sans Bengali" : L"Nirmala UI";
  }();
  return face;
}
} // namespace

void CandidateWindow::RebuildFont() {
  if (font_ != nullptr) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  // 11 pt at the current DPI.
  const int height = -MulDiv(11, static_cast<int>(dpi_), 72);
  font_ = CreateFontW(height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                      DEFAULT_PITCH | FF_DONTCARE, osFont_ ? BanglaCandidateFace() : L"Segoe UI");
}

void CandidateWindow::AdoptDpi(UINT dpi) {
  if (dpi == 0 || dpi == dpi_) {
    return;
  }
  dpi_ = dpi;
  RebuildFont();
  if (shown_) {
    LayoutEntries();
    Refresh();
  }
}

void CandidateWindow::Refresh() const {
  if (window_ != nullptr) {
    InvalidateRect(window_, nullptr, FALSE);
  }
}

void CandidateWindow::AnnounceSelection() const {
  if (window_ != nullptr && shown_) {
    NotifyWinEvent(EVENT_OBJECT_SELECTION, window_, OBJID_CLIENT, selection_ + 1);
  }
}

void CandidateWindow::Show() {
  if (!enabled_ || entries_.empty()) {
    Hide();
    return;
  }
  if (window_ == nullptr && !Create()) {
    return;
  }
  AdoptDpi(GetDpiForWindow(window_));
  LayoutEntries();
  ShowWindow(window_, SW_SHOWNOACTIVATE);
  SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  Refresh();
  shown_ = true;
  NotifyWinEvent(EVENT_OBJECT_SHOW, window_, OBJID_CLIENT, CHILDID_SELF);
  NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, window_, OBJID_CLIENT, CHILDID_SELF);
  NotifyWinEvent(EVENT_OBJECT_FOCUS, window_, OBJID_CLIENT, selection_ + 1);
}

void CandidateWindow::Hide() {
  hover_ = -1;
  if (window_ != nullptr && shown_) {
    ShowWindow(window_, SW_HIDE);
    shown_ = false;
    NotifyWinEvent(EVENT_OBJECT_HIDE, window_, OBJID_CLIENT, CHILDID_SELF);
  }
}

void CandidateWindow::SetCandidates(const std::vector<std::wstring> &candidates) {
  const bool wasShown = shown_;
  entries_.assign(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(std::min(
                                                               candidates.size(), kMaxEntries)));
  selection_ = 0;
  hover_ = -1;
  if (!enabled_ || entries_.empty()) {
    Hide();
    return;
  }
  if (window_ == nullptr) {
    Create();
  }
  if (window_ != nullptr) {
    // The entries have no child windows, so the list contents ride in
    // the window title where MSAA/UIA clients can read them.
    std::wstring title = std::wstring(kBaseTitle) + L":";
    for (size_t i = 0; i < entries_.size(); ++i) {
      title += L" " + LabelFor(i, entries_[i]);
      if (i + 1 < entries_.size()) {
        title += L",";
      }
    }
    SetWindowTextW(window_, title.c_str());
  }
  Show();
  if (wasShown && window_ != nullptr) {
    NotifyWinEvent(EVENT_OBJECT_REORDER, window_, OBJID_CLIENT, CHILDID_SELF);
    AnnounceSelection();
  }
}

void CandidateWindow::ClearCandidates() {
  entries_.clear();
  entryRects_.clear();
  selection_ = 0;
  hover_ = -1;
  if (window_ != nullptr) {
    SetWindowTextW(window_, kBaseTitle);
  }
  Hide();
}

void CandidateWindow::SetSelectedIndex(int index) {
  if (index < 0 || index >= static_cast<int>(entries_.size())) {
    return;
  }
  selection_ = index;
  if (shown_) {
    Refresh();
    AnnounceSelection();
  }
}

std::wstring CandidateWindow::GetCandidate(size_t index) const {
  return index < entries_.size() ? entries_[index] : std::wstring{};
}

void CandidateWindow::SelectNext() {
  if (!entries_.empty()) {
    SetSelectedIndex((selection_ + 1) % static_cast<int>(entries_.size()));
  }
}

void CandidateWindow::SelectPrev() {
  if (!entries_.empty()) {
    const int count = static_cast<int>(entries_.size());
    SetSelectedIndex((selection_ - 1 + count) % count);
  }
}

void CandidateWindow::MoveToComposition(TfEditCookie ec, ITfContext *pContext,
                                        ITfComposition *pComposition) {
  if (window_ == nullptr) {
    return;
  }

  RECT anchor{};
  bool anchored = false;

  if (pComposition != nullptr) {
    com::ComPtr<ITfRange> compositionRange;
    if (SUCCEEDED(pComposition->GetRange(compositionRange.put())) && compositionRange) {
      anchored = RangeScreenRect(ec, pContext, compositionRange.get(), anchor);
    }
  }
  if (!anchored && pContext != nullptr) {
    TF_SELECTION selection{};
    ULONG fetched = 0;
    if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched))) {
      // The selection hands over an owned range; adopt it so it is
      // released exactly once on every path.
      com::ComPtr<ITfRange> selectionRange = com::ComPtr<ITfRange>::adopt(selection.range);
      if (fetched > 0 && selectionRange) {
        anchored = RangeScreenRect(ec, pContext, selectionRange.get(), anchor);
      }
    }
  }
  if (!anchored) {
    GUITHREADINFO threadInfo{};
    threadInfo.cbSize = sizeof(threadInfo);
    if (GetGUIThreadInfo(0, &threadInfo) && threadInfo.hwndCaret != nullptr) {
      POINT caret{.x = threadInfo.rcCaret.left, .y = threadInfo.rcCaret.bottom};
      ClientToScreen(threadInfo.hwndCaret, &caret);
      anchor = {.left = caret.x, .top = caret.y - 20, .right = caret.x + 2, .bottom = caret.y};
      anchored = true;
    }
  }
  if (!anchored) {
    if (followPointer_) {
      POINT cursor{};
      GetCursorPos(&cursor);
      anchor = {.left = cursor.x, .top = cursor.y, .right = cursor.x + 2, .bottom = cursor.y + 20};
    } else {
      RECT work{.left = 0,
                .top = 0,
                .right = GetSystemMetrics(SM_CXSCREEN),
                .bottom = GetSystemMetrics(SM_CYSCREEN)};
      SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
      anchor = {.left = work.left + 40,
                .top = work.top + 80,
                .right = work.left + 42,
                .bottom = work.top + 100};
    }
  }

  const RECT work = WorkAreaForRect(anchor);
  const int pad = Scale(4, dpi_);
  int x = static_cast<int>(anchor.left) + pad;
  int y = static_cast<int>(anchor.bottom) + pad;
  if (x + popupWidth_ > work.right) {
    x = static_cast<int>(work.right) - popupWidth_ - pad;
  }
  if (y + popupHeight_ > work.bottom) {
    y = static_cast<int>(anchor.top) - popupHeight_ - pad;
  }
  x = std::max(static_cast<int>(work.left), x);
  y = std::max(static_cast<int>(work.top), y);
  SetWindowPos(window_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void CandidateWindow::LayoutEntries() {
  if (window_ == nullptr || entries_.empty()) {
    return;
  }
  const HDC measureDc = GetDC(window_);
  if (measureDc == nullptr) {
    return;
  }
  const int rowHeight = Scale(28, dpi_);
  const int margin = Scale(5, dpi_);
  const int textPad = Scale(10, dpi_);
  const size_t count = std::min(entries_.size(), kMaxEntries);

  std::vector<int> labelWidths(count, 0);
  {
    const ScopedSelect fontGuard(measureDc, font_);
    for (size_t i = 0; i < count; ++i) {
      const std::wstring label = LabelFor(i, entries_[i]);
      SIZE extent{};
      GetTextExtentPoint32W(measureDc, label.c_str(), static_cast<int>(label.size()), &extent);
      labelWidths[i] = static_cast<int>(extent.cx);
    }
  }
  ReleaseDC(window_, measureDc);

  entryRects_.assign(count, RECT{});
  if (orientation_ == suborno::engine::CandidateOrientation::Horizontal) {
    const int gap = Scale(4, dpi_);
    int x = margin;
    for (size_t i = 0; i < count; ++i) {
      const int itemWidth = labelWidths[i] + textPad * 2;
      entryRects_[i] = {
          .left = x, .top = margin, .right = x + itemWidth, .bottom = margin + rowHeight};
      x += itemWidth + gap;
    }
    popupWidth_ = std::max(Scale(120, dpi_), x - gap + margin);
    popupHeight_ = rowHeight + margin * 2;
  } else {
    const int minWidth = Scale(168, dpi_);
    int widest = minWidth - textPad * 2 - margin * 2;
    for (const int width : labelWidths) {
      widest = std::max(widest, width);
    }
    popupWidth_ = std::max(minWidth, widest + textPad * 2 + margin * 2);
    const int rows = fixedHeight_ ? std::max(static_cast<int>(count), 4) : static_cast<int>(count);
    popupHeight_ = rows * rowHeight + margin * 2;
    for (size_t i = 0; i < count; ++i) {
      const int top = margin + static_cast<int>(i) * rowHeight;
      entryRects_[i] = {
          .left = margin, .top = top, .right = popupWidth_ - margin, .bottom = top + rowHeight};
    }
  }

  // A long entry (or a full horizontal row) can exceed the monitor;
  // cap the popup to the work area and let painting ellipsize text.
  RECT windowRect{};
  GetWindowRect(window_, &windowRect);
  const RECT work = WorkAreaForRect(windowRect);
  const int maxWidth = static_cast<int>(work.right - work.left) - margin * 2;
  if (maxWidth > 0 && popupWidth_ > maxWidth) {
    popupWidth_ = maxWidth;
    for (RECT &rect : entryRects_) {
      rect.right = std::min<LONG>(rect.right, popupWidth_ - margin);
    }
  }

  SetWindowPos(window_, HWND_TOPMOST, 0, 0, popupWidth_, popupHeight_, SWP_NOMOVE | SWP_NOACTIVATE);
  const int corner = Scale(8, dpi_);
  if (HRGN region = CreateRoundRectRgn(0, 0, popupWidth_ + 1, popupHeight_ + 1, corner, corner)) {
    if (!SetWindowRgn(window_, region, TRUE)) {
      DeleteObject(region); // ownership passes only on success
    }
  }
}

int CandidateWindow::EntryAtPoint(int x, int y) const noexcept {
  const POINT point{.x = x, .y = y};
  for (size_t i = 0; i < entryRects_.size(); ++i) {
    if (PtInRect(&entryRects_[i], point)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void CandidateWindow::Paint(HWND hwnd) {
  PAINTSTRUCT paint{};
  const HDC screenDc = BeginPaint(hwnd, &paint);
  RECT client{};
  GetClientRect(hwnd, &client);
  const int width = static_cast<int>(client.right - client.left);
  const int height = static_cast<int>(client.bottom - client.top);

  const DcPtr bufferDc(CreateCompatibleDC(screenDc));
  const GdiPtr bitmap(
      bufferDc ? CreateCompatibleBitmap(screenDc, std::max(1, width), std::max(1, height))
               : nullptr);
  if (!bufferDc || !bitmap) {
    EndPaint(hwnd, &paint);
    return;
  }
  const ScopedSelect bitmapGuard(bufferDc.get(), bitmap.get());

  const ThemePalette &palette = GetThemePalette(theme_);
  if (const GdiPtr background{CreateSolidBrush(palette.windowBg)}) {
    FillRect(bufferDc.get(), &client, static_cast<HBRUSH>(background.get()));
  } else {
    FillRect(bufferDc.get(), &client, GetSysColorBrush(COLOR_WINDOW));
  }

  const int outerCorner = Scale(8, dpi_);
  if (const GdiPtr borderPen{CreatePen(PS_SOLID, 1, palette.border)}) {
    const ScopedSelect penGuard(bufferDc.get(), borderPen.get());
    const ScopedSelect brushGuard(bufferDc.get(), GetStockObject(NULL_BRUSH));
    RoundRect(bufferDc.get(), client.left, client.top, client.right, client.bottom, outerCorner,
              outerCorner);
  }

  const int textPad = Scale(10, dpi_);
  const int itemCorner = Scale(6, dpi_);
  SetBkMode(bufferDc.get(), TRANSPARENT);
  const ScopedSelect fontGuard(bufferDc.get(), font_);

  const size_t count = std::min(entries_.size(), entryRects_.size());
  for (size_t i = 0; i < count; ++i) {
    const RECT &item = entryRects_[i];
    const bool selected = static_cast<int>(i) == selection_;
    const bool hovered = static_cast<int>(i) == hover_;
    if (selected || hovered) {
      const COLORREF fill = selected ? palette.accent : palette.surfaceHover;
      if (const GdiPtr highlight{CreateSolidBrush(fill)}) {
        const ScopedSelect penGuard(bufferDc.get(), GetStockObject(NULL_PEN));
        const ScopedSelect brushGuard(bufferDc.get(), highlight.get());
        RoundRect(bufferDc.get(), item.left, item.top, item.right + 1, item.bottom + 1, itemCorner,
                  itemCorner);
      }
    }
    SetTextColor(bufferDc.get(), selected ? palette.accentText : palette.textPrimary);
    RECT textRect{.left = item.left + textPad,
                  .top = item.top,
                  .right = item.right - textPad,
                  .bottom = item.bottom};
    const std::wstring label = LabelFor(i, entries_[i]);
    DrawTextW(bufferDc.get(), label.c_str(), -1, &textRect,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
  }

  BitBlt(screenDc, 0, 0, width, height, bufferDc.get(), 0, 0, SRCCOPY);
  EndPaint(hwnd, &paint);
}

LRESULT CandidateWindow::HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
  case WM_PAINT:
    Paint(hwnd);
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_DPICHANGED:
    AdoptDpi(HIWORD(wParam));
    return 0;
  case WM_MOUSEMOVE: {
    const int index =
        EntryAtPoint(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
    if (index != hover_) {
      hover_ = index;
      Refresh();
    }
    TRACKMOUSEEVENT tracking{
        .cbSize = sizeof(tracking), .dwFlags = TME_LEAVE, .hwndTrack = hwnd, .dwHoverTime = 0};
    TrackMouseEvent(&tracking);
    return 0;
  }
  case WM_MOUSELEAVE:
    if (hover_ != -1) {
      hover_ = -1;
      Refresh();
    }
    return 0;
  case WM_LBUTTONUP: {
    const int index =
        EntryAtPoint(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
    if (pickHandler_ && index >= 0 && index < static_cast<int>(entries_.size())) {
      pickHandler_(static_cast<size_t>(index));
    }
    return 0;
  }
  default:
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
}

LRESULT CALLBACK CandidateWindow::WindowProcedure(HWND hwnd, UINT message, WPARAM wParam,
                                                  LPARAM lParam) {
  CandidateWindow *self = nullptr;
  if (message == WM_NCCREATE) {
    const auto *create = reinterpret_cast<const CREATESTRUCTW *>(lParam);
    self = static_cast<CandidateWindow *>(create->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<CandidateWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (self == nullptr) {
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
  return self->HandleMessage(hwnd, message, wParam, lParam);
}

} // namespace suborno::tsf
