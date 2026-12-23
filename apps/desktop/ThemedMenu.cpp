// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "ThemedMenu.h"
#include "AccessibilityProvider.h"
#include "ThemeDraw.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace suborno::app {

namespace {

constexpr wchar_t kMenuClassName[] = L"SubornoThemedMenuPopup";
constexpr UINT kSubmenuHoverTimerId = 10;
constexpr UINT kOutsideClickTimerId = 11;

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
  HWND previousForeground = nullptr;
  bool restoreForegroundOnDismiss = true;
  // True while navigation is keyboard-driven, so the focused row gets a
  // visible accent outline in addition to the hover fill (BUG-008).
  bool keyboardNav = false;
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
    lvl->itemRects.push_back({.left = padX, .top = y, .right = lvl->width - padX, .bottom = y + h});
    y += h;
  }

  RECT rc{.left = anchor.x,
          .top = alignBottom ? (anchor.y - lvl->height) : anchor.y,
          .right = anchor.x + lvl->width,
          .bottom = alignBottom ? anchor.y : (anchor.y + lvl->height)};

  // Clamp or flip submenu relative to monitor work area
  HMONITOR hMon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{};
  mi.cbSize = sizeof(MONITORINFO);
  RECT wa{.left = 0,
          .top = 0,
          .right = GetSystemMetrics(SM_CXSCREEN),
          .bottom = GetSystemMetrics(SM_CYSCREEN)};
  if (hMon && GetMonitorInfoW(hMon, &mi)) {
    wa = mi.rcWork;
  }
  if (parentRowScreen != nullptr && rc.right > wa.right) {
    rc.left = parentRowScreen->left - lvl->width + 2;
    rc.right = rc.left + lvl->width;
  }
  draw::ClampRectToMonitorWorkArea(rc);

  RegisterMenuClass(st.hInst);
  const DWORD exStyle =
      WS_EX_TOOLWINDOW | WS_EX_TOPMOST | (lvl->depth == 0 ? 0UL : WS_EX_NOACTIVATE);
  lvl->hwnd = CreateWindowExW(exStyle, kMenuClassName, L"", WS_POPUP, rc.left, rc.top, lvl->width,
                              lvl->height, nullptr, nullptr, st.hInst, lvl.get());
  if (!lvl->hwnd)
    return nullptr;

  ShowWindow(lvl->hwnd, lvl->depth == 0 ? SW_SHOW : SW_SHOWNOACTIVATE);
  UpdateWindow(lvl->hwnd);
  MenuLevel *raw = lvl.get();
  st.levels.push_back(std::move(lvl));
  return raw;
}

void OpenSubmenuIfNeeded(MenuLevel *lvl, int idx);

// Moves real Win32 focus to the deepest open level so UIA
// HasKeyboardFocus (which requires GetFocus() == the element's window)
// tells the truth about the keyboard-focused row (BUG-008). Optionally
// focuses the first selectable row, as native menus do when a submenu
// is opened from the keyboard.
void FocusDeepestLevel(MenuState &st, bool selectFirst) {
  if (st.levels.empty()) {
    return;
  }
  MenuLevel *deepest = st.levels.back().get();
  if (selectFirst && deepest->hoveredIdx < 0) {
    for (size_t i = 0; i < deepest->items->size(); ++i) {
      if (!(*deepest->items)[i].separator) {
        deepest->hoveredIdx = static_cast<int>(i);
        break;
      }
    }
  }
  if (deepest->hwnd) {
    SetFocus(deepest->hwnd);
    InvalidateRect(deepest->hwnd, nullptr, FALSE);
  }
}

bool HandleMenuKey(MenuState &st, UINT key) {
  if (key == VK_ESCAPE) {
    st.running = false;
    return true;
  }

  if (st.levels.empty()) {
    return false;
  }
  st.keyboardNav = true;

  MenuLevel *active = st.levels.back().get();
  const int count = static_cast<int>(active->items->size());
  // Tab/Shift+Tab walk the same order as Down/Up (BUG-008).
  const bool tabDown = key == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000) == 0;
  const bool tabUp = key == VK_TAB && !tabDown;
  if ((key == VK_DOWN || key == VK_UP || tabDown || tabUp) && count > 0) {
    const int step = (key == VK_DOWN || tabDown) ? 1 : -1;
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
      const size_t before = st.levels.size();
      OpenSubmenuIfNeeded(active, active->hoveredIdx);
      if (st.levels.size() > before) {
        FocusDeepestLevel(st, true);
      }
    }
    return true;
  }

  if (key == VK_LEFT) {
    if (st.levels.size() > 1) {
      CloseLevelsFrom(st, st.levels.size() - 1);
      FocusDeepestLevel(st, false);
    }
    return true;
  }

  if (key == VK_RETURN || key == VK_SPACE) {
    if (active->hoveredIdx >= 0 && active->hoveredIdx < count) {
      const auto &item = (*active->items)[static_cast<size_t>(active->hoveredIdx)];
      if (!item.children.empty()) {
        const size_t before = st.levels.size();
        OpenSubmenuIfNeeded(active, active->hoveredIdx);
        if (st.levels.size() > before) {
          FocusDeepestLevel(st, true);
        }
      } else {
        st.selectedId = item.id;
        st.running = false;
      }
    }
    return true;
  }

  return false;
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
  POINT childAnchor{.x = rowScreen.right - 2, .y = rowScreen.top - draw::DpiScale(4, st.dpi)};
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

  if (msg == WM_GETOBJECT) {
    // Live element source (BUG-006): rebuilt on every getter; the
    // guard keeps an outliving provider from touching freed state.
    auto buildElements = [hwnd, lvl]() -> std::vector<AccessibilityElement> {
      if (!IsWindow(hwnd) ||
          reinterpret_cast<MenuLevel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)) != lvl) {
        return {};
      }
      if (!lvl->state) {
        return {};
      }
      MenuState &st = *lvl->state;
      std::vector<AccessibilityElement> elements;
      if (lvl->items != nullptr) {
        elements.reserve(lvl->items->size());
        for (size_t i = 0; i < lvl->items->size(); ++i) {
          const auto &item = (*lvl->items)[i];
          if (item.separator) {
            continue;
          }
          // Submenu parents carry command id 0; encode their row index
          // negatively so the UIA SetFocus message can still name them.
          const int elementId = item.id != 0 ? static_cast<int>(item.id) : -static_cast<int>(i) - 1;
          AccessibilityElement element{.id = elementId,
                                       .name = item.text,
                                       .bounds = lvl->itemRects[i],
                                       .controlType = UIA_MenuItemControlTypeId,
                                       .enabled = true,
                                       .invoke = true};
          // Every row is reachable by keyboard (arrows/Tab) in the
          // deepest open level; that level's hovered row is the
          // keyboard-focused one (BUG-008). Parent levels keep their
          // hovered row for the open submenu but do not claim focus.
          element.keyboardFocusable = true;
          element.hasKeyboardFocus = !st.levels.empty() && st.levels.back().get() == lvl &&
                                     static_cast<int>(i) == lvl->hoveredIdx;
          // Checked/radio items and submenu parents must expose their state,
          // not just their label: Toggle for check marks, SelectionItem for
          // radio groups, ExpandCollapse for items that open a submenu.
          // toggleable comes from the item kind (checkable), never from the
          // current checked state, or the Toggle pattern would vanish when
          // the item is unchecked (BUG-029).
          element.toggleable = item.checkable && !item.radio;
          element.toggleState = item.checked;
          element.selectable = item.radio;
          element.isSelected = item.radio && item.checked;
          element.expandable = !item.children.empty();
          // A submenu is expanded only while the next menu level actually
          // shows this item's children (same identity check as
          // OpenSubmenuIfNeeded); otherwise it is collapsed.
          const size_t childDepth = static_cast<size_t>(lvl->depth + 1);
          element.expandState = (element.expandable && st.levels.size() > childDepth &&
                                 st.levels[childDepth]->items == &item.children)
                                    ? ExpandCollapseState_Expanded
                                    : ExpandCollapseState_Collapsed;
          elements.push_back(std::move(element));
        }
      }
      return elements;
    };
    LRESULT result = 0;
    if (HandleAccessibilityGetObject(hwnd, wParam, lParam, L"Suborno Menu", buildElements,
                                     result)) {
      return result;
    }
  }

  switch (msg) {
  case WM_MOUSEACTIVATE:
    return lvl->depth == 0 ? MA_ACTIVATE : MA_NOACTIVATE;
  case WM_ACTIVATE:
    // Outside-click dismissal must not depend solely on the 20 ms
    // GetAsyncKeyState poll in Track(): a short synthetic (or fast
    // physical) right-click can press and release between polls, and
    // the receiver's context menu then swallows the cleanup Escape,
    // cascading into the next scenario. Like native menus, dismiss
    // deterministically when activation leaves every menu level.
    if (LOWORD(wParam) == WA_INACTIVE) {
      const HWND other = reinterpret_cast<HWND>(lParam);
      bool otherIsMenu = false;
      for (const auto &level : st.levels) {
        if (level && level->hwnd == other) {
          otherIsMenu = true;
          break;
        }
      }
      if (!otherIsMenu) {
        st.running = false;
        st.restoreForegroundOnDismiss = false;
      }
    }
    return 0;
  case WM_KEYDOWN:
    // Focus moves to the deepest level when a submenu opens from the
    // keyboard, so keys can arrive at any level (BUG-008).
    if (HandleMenuKey(st, static_cast<UINT>(wParam))) {
      return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
  case kAccessibilitySetFocusMessage: {
    // UIA SetFocus on a row: make it this level's keyboard-focused row
    // and close deeper levels, without activating or expanding it.
    const int wantedId = static_cast<int>(wParam);
    for (size_t i = 0; i < lvl->items->size(); ++i) {
      const auto &item = (*lvl->items)[i];
      const int elementId = item.id != 0 ? static_cast<int>(item.id) : -static_cast<int>(i) - 1;
      if (!item.separator && elementId == wantedId) {
        CloseLevelsFrom(st, static_cast<size_t>(lvl->depth + 1));
        lvl->hoveredIdx = static_cast<int>(i);
        st.keyboardNav = true;
        SetFocus(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
      }
    }
    return 0;
  }
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEMOVE: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    int newHover = -1;
    for (size_t i = 0; i < lvl->itemRects.size(); ++i) {
      if (!(*lvl->items)[i].separator && PtInRect(&lvl->itemRects[i], pt)) {
        newHover = static_cast<int>(i);
        break;
      }
    }
    if (newHover != lvl->hoveredIdx) {
      lvl->hoveredIdx = newHover;
      st.keyboardNav = false;
      InvalidateRect(hwnd, nullptr, FALSE);
      st.pendingSubParentDepth = lvl->depth;
      st.pendingSubItemIdx = newHover;
      SetTimer(hwnd, kSubmenuHoverTimerId, 90, nullptr);
    }
    TRACKMOUSEEVENT tme{.cbSize = sizeof(TRACKMOUSEEVENT),
                        .dwFlags = TME_LEAVE,
                        .hwndTrack = hwnd,
                        .dwHoverTime = 0};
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
    }
    return 0;
  case WM_LBUTTONUP: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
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
          // Keyboard focus ring (BUG-008): accent outline so the focused
          // row is distinguishable from a merely hovered one.
          if (st.keyboardNav && !st.levels.empty() && st.levels.back().get() == lvl) {
            HPEN ringPen = CreatePen(PS_SOLID, std::max(1, draw::DpiScale(2, st.dpi)), pal.accent);
            HPEN oldRingPen = static_cast<HPEN>(SelectObject(hdc, ringPen));
            HBRUSH oldRingBr = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(NULL_BRUSH)));
            RoundRect(hdc, ir.left, ir.top, ir.right, ir.bottom, rItem * 2, rItem * 2);
            SelectObject(hdc, oldRingBr);
            SelectObject(hdc, oldRingPen);
            DeleteObject(ringPen);
          }
        }

        if (item.checked || item.radio) {
          RECT gRc{.left = ir.left + draw::DpiScale(2, st.dpi),
                   .top = ir.top + draw::DpiScale(2, st.dpi),
                   .right = ir.left + gutterW - draw::DpiScale(2, st.dpi),
                   .bottom = ir.bottom - draw::DpiScale(2, st.dpi)};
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
        RECT textRc{.left = ir.left + gutterW + draw::DpiScale(4, st.dpi),
                    .top = ir.top,
                    .right = ir.right - arrowW,
                    .bottom = ir.bottom};
        DrawTextW(hdc, item.text.c_str(), -1, &textRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (!item.children.empty()) {
          RECT chevRc{
              .left = ir.right - arrowW, .top = ir.top, .right = ir.right, .bottom = ir.bottom};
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
  st.previousForeground = GetForegroundWindow();
  st.prevLeftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
  st.prevRightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;

  MenuLevel *root = CreateMenuLevel(st, items, anchor, alignBottom, minWidthPx, nullptr);
  if (!root || !root->hwnd) {
    DeleteObject(st.font);
    return 0;
  }

  if (!SetForegroundWindow(root->hwnd) || GetForegroundWindow() != root->hwnd) {
    CloseLevelsFrom(st, 0);
    if (st.font) {
      DeleteObject(st.font);
    }
    return 0;
  }
  SetFocus(root->hwnd);
  SetTimer(root->hwnd, kOutsideClickTimerId, 20, nullptr);

  MSG msg{};
  while (st.running && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    // The low bit reports a press since the previous call, so a click
    // that starts and ends between two polls still registers as an
    // edge. Track() primed both keys before the loop, so the opening
    // click cannot produce a stale edge here.
    const SHORT leftState = GetAsyncKeyState(VK_LBUTTON);
    const SHORT rightState = GetAsyncKeyState(VK_RBUTTON);
    const bool leftDown = (leftState & 0x8000) != 0;
    const bool rightDown = (rightState & 0x8000) != 0;
    const bool leftEdge = (leftDown && !st.prevLeftDown) || (leftState & 0x0001) != 0;
    const bool rightEdge = (rightDown && !st.prevRightDown) || (rightState & 0x0001) != 0;
    if (leftEdge || rightEdge) {
      POINT pt{};
      GetCursorPos(&pt);
      if (!IsPointInAnyMenu(st, pt)) {
        st.running = false;
        st.restoreForegroundOnDismiss = false;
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

  // Focus may sit in a submenu level opened from the keyboard (BUG-008),
  // so any open level counts as the menu holding the foreground.
  bool menuHadForeground = false;
  for (const auto &lvl : st.levels) {
    if (lvl && lvl->hwnd && GetForegroundWindow() == lvl->hwnd) {
      menuHadForeground = true;
      break;
    }
  }
  const HWND previousForeground = st.previousForeground;
  CloseLevelsFrom(st, 0);
  if (menuHadForeground && st.restoreForegroundOnDismiss && previousForeground &&
      IsWindow(previousForeground)) {
    SetForegroundWindow(previousForeground);
  }
  if (st.font) {
    DeleteObject(st.font);
  }
  return st.selectedId;
}

} // namespace suborno::app
