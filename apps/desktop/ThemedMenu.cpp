// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ThemedMenu.h"
#include "ThemeDraw.h"

#include <algorithm>
#include <memory>

namespace suborno::app {

namespace {

constexpr wchar_t kMenuClassName[] = L"SubornoThemedMenuPopup";
constexpr UINT kSubmenuHoverTimerId = 10;
constexpr UINT kOutsideClickTimerId = 11;
constexpr UINT kKeyboardPollTimerId = 12;
constexpr UINT kKeyboardPollIntervalMs = 15;

struct MenuState;

struct MenuLevel {
  HWND hwnd = nullptr;
  const std::vector<ThemedMenuItem> *items = nullptr;
  std::vector<RECT> itemRects;
  int hoveredIdx = -1;
  int width = 180;
  int height = 60;
  MenuState *state = nullptr;
  int depth = 0;
};

struct MenuState {
  HINSTANCE hInst = nullptr;
  suborno::tsf::ThemePalette pal{};
  UINT dpi = 96;
  HFONT font = nullptr;
  std::vector<std::unique_ptr<MenuLevel>> levels;
  bool running = true;
  UINT selectedId = 0;
  bool prevLeftDown = false;
  bool prevRightDown = false;
  int pendingSubParentDepth = -1;
  int pendingSubItemIdx = -1;
  bool previousEscapeDown = false;
  bool previousUpDown = false;
  bool previousDownDown = false;
  bool previousLeftDown = false;
  bool previousRightDown = false;
  bool previousEnterDown = false;
};

void CloseLevelsFrom(MenuState &st, size_t fromDepth) {
  while (st.levels.size() > fromDepth) {
    auto lvl = std::move(st.levels.back());
    st.levels.pop_back();
    if (lvl && lvl->hwnd) {
      DestroyWindow(lvl->hwnd);
    }
  }
}

bool IsPointInAnyMenu(const MenuState &st, POINT ptScreen) {
  for (const auto &lvl : st.levels) {
    if (!lvl || !lvl->hwnd)
      continue;
    RECT rc{};
    GetWindowRect(lvl->hwnd, &rc);
    if (PtInRect(&rc, ptScreen))
      return true;
  }
  return false;
}

LRESULT CALLBACK MenuWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

void RegisterMenuClass(HINSTANCE hInst) {
  static bool registered = false;
  if (registered)
    return;
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(WNDCLASSEXW);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
  wc.lpfnWndProc = MenuWndProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kMenuClassName;
  RegisterClassExW(&wc);
  registered = true;
}

MenuLevel *CreateMenuLevel(MenuState &st, const std::vector<ThemedMenuItem> &items, POINT anchor,
                           bool alignBottom, int minWidthPx,
                           const RECT *parentRowScreen = nullptr) {
  auto lvl = std::make_unique<MenuLevel>();
  lvl->items = &items;
  lvl->state = &st;
  lvl->depth = static_cast<int>(st.levels.size());

  const UINT dpi = st.dpi;
  const int rowH = draw::DpiScale(30, dpi);
  const int sepH = draw::DpiScale(9, dpi);
  const int padX = draw::DpiScale(6, dpi);
  const int padY = draw::DpiScale(4, dpi);
  const int gutterW = draw::DpiScale(28, dpi);
  const int arrowW = draw::DpiScale(22, dpi);

  HDC hdc = GetDC(nullptr);
  HFONT oldF = static_cast<HFONT>(SelectObject(hdc, st.font));
  int maxTextW = draw::DpiScale(96, dpi);
  int totalH = padY * 2;

  for (const auto &it : items) {
    if (it.separator) {
      totalH += sepH;
      continue;
    }
    SIZE sz{};
    GetTextExtentPoint32W(hdc, it.text.c_str(), static_cast<int>(it.text.size()), &sz);
    maxTextW = std::max(maxTextW, static_cast<int>(sz.cx));
    totalH += rowH;
  }
  SelectObject(hdc, oldF);
  ReleaseDC(nullptr, hdc);

  lvl->width =
      std::max(minWidthPx, maxTextW + gutterW + arrowW + padX * 2 + draw::DpiScale(12, dpi));
  lvl->height = std::max(draw::DpiScale(28, dpi), totalH);

  int y = padY;
  lvl->itemRects.reserve(items.size());
  for (const auto &it : items) {
    const int h = it.separator ? sepH : rowH;
    lvl->itemRects.push_back({padX, y, lvl->width - padX, y + h});
    y += h;
  }

  RECT rc{anchor.x, alignBottom ? (anchor.y - lvl->height) : anchor.y, anchor.x + lvl->width,
          alignBottom ? anchor.y : (anchor.y + lvl->height)};

  // Clamp or flip submenu relative to monitor work area
  HMONITOR hMon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  RECT wa{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
  if (hMon && GetMonitorInfoW(hMon, &mi)) {
    wa = mi.rcWork;
  }
  if (parentRowScreen != nullptr && rc.right > wa.right) {
    rc.left = parentRowScreen->left - lvl->width + 2;
    rc.right = rc.left + lvl->width;
  }
  draw::ClampRectToMonitorWorkArea(rc);

  RegisterMenuClass(st.hInst);
  lvl->hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kMenuClassName,
                              L"", WS_POPUP, rc.left, rc.top, lvl->width, lvl->height, nullptr,
                              nullptr, st.hInst, lvl.get());
  if (!lvl->hwnd)
    return nullptr;

  ShowWindow(lvl->hwnd, SW_SHOWNOACTIVATE);
  UpdateWindow(lvl->hwnd);
  MenuLevel *raw = lvl.get();
  st.levels.push_back(std::move(lvl));
  return raw;
}

void OpenSubmenuIfNeeded(MenuLevel *lvl, int idx);

bool HandleMenuKey(MenuState &st, UINT key) {
  if (key == VK_ESCAPE) {
    st.running = false;
    return true;
  }

  if (st.levels.empty()) {
    return false;
  }

  MenuLevel *active = st.levels.back().get();
  const int count = static_cast<int>(active->items->size());
  if ((key == VK_DOWN || key == VK_UP) && count > 0) {
    const int step = (key == VK_DOWN) ? 1 : -1;
    int next = active->hoveredIdx;
    for (int k = 0; k < count; ++k) {
      next = (next + step + count) % count;
      if (!(*active->items)[static_cast<size_t>(next)].separator) {
        active->hoveredIdx = next;
        InvalidateRect(active->hwnd, nullptr, FALSE);
        break;
      }
    }
    return true;
  }

  if (key == VK_RIGHT) {
    if (active->hoveredIdx >= 0) {
      OpenSubmenuIfNeeded(active, active->hoveredIdx);
    }
    return true;
  }

  if (key == VK_LEFT) {
    if (st.levels.size() > 1) {
      CloseLevelsFrom(st, st.levels.size() - 1);
    }
    return true;
  }

  if (key == VK_RETURN) {
    if (active->hoveredIdx >= 0 && active->hoveredIdx < count) {
      const auto &item = (*active->items)[static_cast<size_t>(active->hoveredIdx)];
      if (!item.children.empty()) {
        OpenSubmenuIfNeeded(active, active->hoveredIdx);
      } else {
        st.selectedId = item.id;
        st.running = false;
      }
    }
    return true;
  }

  return false;
}

void PollKeyboard(MenuState &st) {
  struct KeyBinding {
    int virtualKey;
    bool *previousDown;
  };
  KeyBinding keys[] = {
      {VK_ESCAPE, &st.previousEscapeDown}, {VK_UP, &st.previousUpDown},
      {VK_DOWN, &st.previousDownDown},     {VK_LEFT, &st.previousLeftDown},
      {VK_RIGHT, &st.previousRightDown},   {VK_RETURN, &st.previousEnterDown},
  };

  for (const auto &key : keys) {
    const bool isDown = (GetAsyncKeyState(key.virtualKey) & 0x8000) != 0;
    if (isDown && !*key.previousDown) {
      HandleMenuKey(st, static_cast<UINT>(key.virtualKey));
      if (!st.running) {
        return;
      }
    }
    *key.previousDown = isDown;
  }
}

void OpenSubmenuIfNeeded(MenuLevel *lvl, int idx) {
  if (!lvl || !lvl->state)
    return;
  MenuState &st = *lvl->state;
  const size_t nextDepth = static_cast<size_t>(lvl->depth + 1);
  if (idx < 0 || idx >= static_cast<int>(lvl->items->size())) {
    CloseLevelsFrom(st, nextDepth);
    return;
  }
  const auto &item = (*lvl->items)[static_cast<size_t>(idx)];
  if (item.children.empty()) {
    CloseLevelsFrom(st, nextDepth);
    return;
  }

  // If same submenu is already open, keep it
  if (st.levels.size() > nextDepth && st.levels[nextDepth]->items == &item.children) {
    return;
  }
  CloseLevelsFrom(st, nextDepth);

  RECT rowScreen = lvl->itemRects[static_cast<size_t>(idx)];
  MapWindowPoints(lvl->hwnd, nullptr, reinterpret_cast<POINT *>(&rowScreen), 2);
  POINT childAnchor{rowScreen.right - 2, rowScreen.top - draw::DpiScale(4, st.dpi)};
  CreateMenuLevel(st, item.children, childAnchor, false, 0, &rowScreen);
}

LRESULT CALLBACK MenuWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  MenuLevel *lvl = nullptr;
  if (msg == WM_NCCREATE) {
    auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
    lvl = static_cast<MenuLevel *>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(lvl));
  } else {
    lvl = reinterpret_cast<MenuLevel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (!lvl || !lvl->state)
    return DefWindowProcW(hwnd, msg, wParam, lParam);
  MenuState &st = *lvl->state;

  switch (msg) {
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEMOVE: {
    POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    int newHover = -1;
    for (size_t i = 0; i < lvl->itemRects.size(); ++i) {
      if (!(*lvl->items)[i].separator && PtInRect(&lvl->itemRects[i], pt)) {
        newHover = static_cast<int>(i);
        break;
      }
    }
    if (newHover != lvl->hoveredIdx) {
      lvl->hoveredIdx = newHover;
      InvalidateRect(hwnd, nullptr, FALSE);
      st.pendingSubParentDepth = lvl->depth;
      st.pendingSubItemIdx = newHover;
      SetTimer(hwnd, kSubmenuHoverTimerId, 90, nullptr);
    }
    TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&tme);
    return 0;
  }
  case WM_MOUSELEAVE: {
    if (lvl->hoveredIdx != -1) {
      const size_t nextDepth = static_cast<size_t>(lvl->depth + 1);
      const bool childOpenForHovered =
          (st.levels.size() > nextDepth) && (lvl->hoveredIdx >= 0) &&
          (*lvl->items)[static_cast<size_t>(lvl->hoveredIdx)].children.data() ==
              st.levels[nextDepth]->items->data();
      if (!childOpenForHovered) {
        lvl->hoveredIdx = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
    }
    return 0;
  }
  case WM_TIMER:
    if (wParam == kSubmenuHoverTimerId) {
      KillTimer(hwnd, kSubmenuHoverTimerId);
      if (st.pendingSubParentDepth == lvl->depth) {
        OpenSubmenuIfNeeded(lvl, st.pendingSubItemIdx);
      }
    } else if (wParam == kKeyboardPollTimerId && lvl->depth == 0) {
      // The top bar and its themed popups are intentionally WS_EX_NOACTIVATE.
      // They therefore cannot reliably receive WM_KEYDOWN. Poll real key state
      // on the owner thread so Escape and arrow/Enter navigation still work
      // without stealing focus from the current text-input application.
      PollKeyboard(st);
    }
    return 0;
  case WM_LBUTTONUP: {
    POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    for (size_t i = 0; i < lvl->itemRects.size(); ++i) {
      const auto &item = (*lvl->items)[i];
      if (item.separator || !PtInRect(&lvl->itemRects[i], pt))
        continue;
      if (!item.children.empty()) {
        OpenSubmenuIfNeeded(lvl, static_cast<int>(i));
      } else {
        st.selectedId = item.id;
        st.running = false;
      }
      return 0;
    }
    return 0;
  }
  case WM_PAINT: {
    PAINTSTRUCT ps{};
    HDC screenDc = BeginPaint(hwnd, &ps);
    RECT rc{};
    GetClientRect(hwnd, &rc);
    {
      draw::BufferedPaint bp(hwnd, screenDc, rc);
      HDC hdc = bp.Dc();
      const auto &pal = st.pal;

      HBRUSH bgBr = CreateSolidBrush(pal.windowBg);
      FillRect(hdc, &rc, bgBr);
      DeleteObject(bgBr);

      HPEN borderPen = CreatePen(PS_SOLID, 1, pal.border);
      HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, borderPen));
      HBRUSH oldBr = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(NULL_BRUSH)));
      Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
      SelectObject(hdc, oldPen);
      SelectObject(hdc, oldBr);
      DeleteObject(borderPen);

      SetBkMode(hdc, TRANSPARENT);
      HFONT oldF = static_cast<HFONT>(SelectObject(hdc, st.font));

      const int gutterW = draw::DpiScale(28, st.dpi);
      const int arrowW = draw::DpiScale(20, st.dpi);
      const int rItem = draw::DpiScale(4, st.dpi);

      for (size_t i = 0; i < lvl->items->size(); ++i) {
        const auto &item = (*lvl->items)[i];
        const RECT &ir = lvl->itemRects[i];
        if (item.separator) {
          const int midY = (ir.top + ir.bottom) / 2;
          HPEN sp = CreatePen(PS_SOLID, 1, pal.subtleBorder);
          HPEN op = static_cast<HPEN>(SelectObject(hdc, sp));
          MoveToEx(hdc, ir.left + draw::DpiScale(4, st.dpi), midY, nullptr);
          LineTo(hdc, ir.right - draw::DpiScale(4, st.dpi), midY);
          SelectObject(hdc, op);
          DeleteObject(sp);
          continue;
        }

        const bool hovered = (static_cast<int>(i) == lvl->hoveredIdx);
        if (hovered) {
          draw::FillRoundRect(hdc, ir, rItem, pal.surfaceHover, pal.surfaceHover, 0);
        }

        if (item.checked || item.radio) {
          RECT gRc{ir.left + draw::DpiScale(2, st.dpi), ir.top + draw::DpiScale(2, st.dpi),
                   ir.left + gutterW - draw::DpiScale(2, st.dpi),
                   ir.bottom - draw::DpiScale(2, st.dpi)};
          if (!hovered) {
            draw::FillRoundRect(hdc, gRc, rItem, pal.surfaceBg, pal.surfaceBg, 0);
          }
          if (item.radio) {
            const int cx = (gRc.left + gRc.right) / 2;
            const int cy = (gRc.top + gRc.bottom) / 2;
            const int rad = std::max(3, draw::DpiScale(3, st.dpi));
            HBRUSH dotBr = CreateSolidBrush(pal.textPrimary);
            HBRUSH oBr = static_cast<HBRUSH>(SelectObject(hdc, dotBr));
            HPEN oPn = static_cast<HPEN>(SelectObject(hdc, GetStockObject(NULL_PEN)));
            Ellipse(hdc, cx - rad, cy - rad, cx + rad + 1, cy + rad + 1);
            SelectObject(hdc, oBr);
            SelectObject(hdc, oPn);
            DeleteObject(dotBr);
          } else {
            draw::DrawCheckmark(hdc, gRc, pal.textPrimary);
          }
        }

        SetTextColor(hdc, pal.textPrimary);
        RECT textRc{ir.left + gutterW + draw::DpiScale(4, st.dpi), ir.top, ir.right - arrowW,
                    ir.bottom};
        DrawTextW(hdc, item.text.c_str(), -1, &textRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (!item.children.empty()) {
          RECT chevRc{ir.right - arrowW, ir.top, ir.right, ir.bottom};
          draw::DrawChevronRight(hdc, chevRc, pal.textSecondary);
        }
      }
      SelectObject(hdc, oldF);
    }
    EndPaint(hwnd, &ps);
    return 0;
  }
  default:
    return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
}

} // namespace

UINT ThemedMenu::Track(HINSTANCE hInst, HWND owner, POINT anchor,
                       const std::vector<ThemedMenuItem> &items,
                       const suborno::tsf::ThemePalette &pal, bool alignBottom, int minWidthPx) {
  if (items.empty())
    return 0;

  MenuState st;
  st.hInst = hInst;
  st.pal = pal;
  st.dpi = owner ? GetDpiForWindow(owner) : 96;
  if (st.dpi == 0)
    st.dpi = 96;
  st.font = draw::CreateUiFont(st.dpi, 10, FW_NORMAL, L"Segoe UI");
  st.prevLeftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
  st.prevRightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;

  MenuLevel *root = CreateMenuLevel(st, items, anchor, alignBottom, minWidthPx, nullptr);
  if (!root || !root->hwnd) {
    DeleteObject(st.font);
    return 0;
  }

  SetTimer(root->hwnd, kOutsideClickTimerId, 20, nullptr);
  SetTimer(root->hwnd, kKeyboardPollTimerId, kKeyboardPollIntervalMs, nullptr);

  MSG msg{};
  while (st.running && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    // Keyboard interaction is handled once by the root timer's edge-triggered
    // GetAsyncKeyState polling. Do not also dispatch WM_KEYDOWN here, or a
    // focused popup could process the same physical key twice.

    const bool leftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool rightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    if ((leftDown && !st.prevLeftDown) || (rightDown && !st.prevRightDown)) {
      POINT pt{};
      GetCursorPos(&pt);
      if (!IsPointInAnyMenu(st, pt)) {
        st.running = false;
      }
    }
    st.prevLeftDown = leftDown;
    st.prevRightDown = rightDown;

    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  if (msg.message == WM_QUIT) {
    PostQuitMessage(static_cast<int>(msg.wParam));
  }

  CloseLevelsFrom(st, 0);
  if (st.font) {
    DeleteObject(st.font);
  }
  return st.selectedId;
}

} // namespace suborno::app
