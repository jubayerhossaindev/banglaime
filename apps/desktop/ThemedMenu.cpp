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
  // Row rects in content coordinates; the visible rect of a row is
  // itemRects[i] shifted up by scrollOffset. When the menu is taller
  // than the work area, height is capped and the overflow scrolls
  // (wheel, arrows, PageUp/PageDown, Home/End) instead of the lower
  // rows being unreachable off-screen.
  std::vector<RECT> itemRects;
  int hoveredIdx = -1;
  int pressedIdx = -1;
  int width = 180;
  int height = 60;
  int contentHeight = 60;
  int scrollOffset = 0;
  MenuState *state = nullptr;
  int depth = 0;
};

int MaxScrollOffset(const MenuLevel &lvl) {
  return std::max(0, lvl.contentHeight - lvl.height);
}

RECT VisibleRowRect(const MenuLevel &lvl, size_t idx) {
  RECT rc = lvl.itemRects[idx];
  rc.top -= lvl.scrollOffset;
  rc.bottom -= lvl.scrollOffset;
  return rc;
}

void ScrollLevelTo(MenuLevel &lvl, int offset) {
  const int clamped = std::clamp(offset, 0, MaxScrollOffset(lvl));
  if (clamped != lvl.scrollOffset) {
    lvl.scrollOffset = clamped;
    if (lvl.hwnd) {
      InvalidateRect(lvl.hwnd, nullptr, FALSE);
    }
  }
}

void EnsureRowVisible(MenuLevel &lvl, int idx) {
  if (idx < 0 || idx >= static_cast<int>(lvl.itemRects.size())) {
    return;
  }
  const RECT &row = lvl.itemRects[static_cast<size_t>(idx)];
  if (row.top - lvl.scrollOffset < 0) {
    ScrollLevelTo(lvl, row.top);
  } else if (row.bottom - lvl.scrollOffset > lvl.height) {
    ScrollLevelTo(lvl, row.bottom - lvl.height);
  }
}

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
    if (it.separator && !it.header) {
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

  // Work area of the monitor the menu actually opens on; the level is
  // capped to it (overflow scrolls) instead of extending off-screen.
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
  const int waW = std::max(1L, wa.right - wa.left);
  const int waH = std::max(1L, wa.bottom - wa.top);

  lvl->width = std::min(
      waW, std::max(minWidthPx, maxTextW + gutterW + arrowW + padX * 2 + draw::DpiScale(12, dpi)));
  lvl->contentHeight = std::max(draw::DpiScale(28, dpi), totalH);
  lvl->height = std::min(waH, lvl->contentHeight);

  int y = padY;
  lvl->itemRects.reserve(items.size());
  for (const auto &it : items) {
    const int h = (it.separator && !it.header) ? sepH : rowH;
    lvl->itemRects.push_back({.left = padX, .top = y, .right = lvl->width - padX, .bottom = y + h});
    y += h;
  }

  RECT rc{.left = anchor.x,
          .top = alignBottom ? (anchor.y - lvl->height) : anchor.y,
          .right = anchor.x + lvl->width,
          .bottom = alignBottom ? anchor.y : (anchor.y + lvl->height)};

  // Clamp or flip submenu relative to monitor work area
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
  draw::ApplyRoundedWindowRegion(lvl->hwnd,
                                 draw::DpiScale(suborno::tsf::design::kRadiusMd, st.dpi));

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
        EnsureRowVisible(*active, next);
        InvalidateRect(active->hwnd, nullptr, FALSE);
        break;
      }
    }
    return true;
  }

  // Paging for menus taller than the work area: move the highlight by
  // roughly one visible page (or to the ends), scrolling to follow.
  if ((key == VK_NEXT || key == VK_PRIOR || key == VK_HOME || key == VK_END) && count > 0) {
    const int rowH = std::max(1, draw::DpiScale(30, st.dpi));
    const int pageRows = std::max(1, active->height / rowH - 1);
    int target = active->hoveredIdx;
    if (key == VK_HOME) {
      target = 0;
    } else if (key == VK_END) {
      target = count - 1;
    } else if (key == VK_NEXT) {
      target = std::min(count - 1, std::max(0, target) + pageRows);
    } else {
      target = std::max(0, (target < 0 ? count - 1 : target) - pageRows);
    }
    // Land on a selectable row, searching outward from the target.
    for (int k = 0; k < count; ++k) {
      const int down = target + k;
      const int up = target - k;
      if (down < count && !(*active->items)[static_cast<size_t>(down)].separator) {
        target = down;
        break;
      }
      if (up >= 0 && !(*active->items)[static_cast<size_t>(up)].separator) {
        target = up;
        break;
      }
    }
    if (target >= 0 && target < count && !(*active->items)[static_cast<size_t>(target)].separator) {
      active->hoveredIdx = target;
      EnsureRowVisible(*active, target);
      InvalidateRect(active->hwnd, nullptr, FALSE);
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

  RECT rowScreen = VisibleRowRect(*lvl, static_cast<size_t>(idx));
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
                                       .bounds = VisibleRowRect(*lvl, i),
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
          element.isSelected = item.radio;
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
        EnsureRowVisible(*lvl, static_cast<int>(i));
        st.keyboardNav = true;
        SetFocus(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
      }
    }
    return 0;
  }
  case WM_ERASEBKGND: {
    // Paint the theme card surface, like the Top Bar erase: returning
    // 1 without painting (the old code) left the popup default white
    // until WM_PAINT, the same white-flash root cause as the Top Bar.
    const HDC eraseDc = reinterpret_cast<HDC>(wParam);
    if (!eraseDc) {
      return 0;
    }
    RECT eraseRc{};
    GetClientRect(hwnd, &eraseRc);
    SetDCBrushColor(eraseDc, st.pal.cardBg);
    return FillRect(eraseDc, &eraseRc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))) != 0 ? 1 : 0;
  }
  case WM_MOUSEWHEEL: {
    // Wheel messages go to the focused level, which may not be the one
    // under the cursor (submenus are NOACTIVATE); scroll the level the
    // cursor is actually over.
    POINT pt{};
    GetCursorPos(&pt);
    MenuLevel *target = lvl;
    for (const auto &level : st.levels) {
      if (!level || !level->hwnd) {
        continue;
      }
      RECT rc{};
      GetWindowRect(level->hwnd, &rc);
      if (PtInRect(&rc, pt)) {
        target = level.get();
      }
    }
    if (MaxScrollOffset(*target) > 0) {
      const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
      const int rows = std::max(1, std::abs(delta) / WHEEL_DELTA) * 3;
      const int rowH = draw::DpiScale(30, st.dpi);
      ScrollLevelTo(*target, target->scrollOffset + (delta > 0 ? -rows * rowH : rows * rowH));
      // Hover must follow the rows now under the cursor.
      RECT rc{};
      GetWindowRect(target->hwnd, &rc);
      POINT clientPt{.x = pt.x - rc.left, .y = pt.y - rc.top + target->scrollOffset};
      int newHover = -1;
      for (size_t i = 0; i < target->itemRects.size(); ++i) {
        if (!(*target->items)[i].separator && PtInRect(&target->itemRects[i], clientPt)) {
          newHover = static_cast<int>(i);
          break;
        }
      }
      if (newHover != target->hoveredIdx) {
        target->hoveredIdx = newHover;
        st.keyboardNav = false;
        st.pendingSubParentDepth = target->depth;
        st.pendingSubItemIdx = newHover;
        SetTimer(target->hwnd, kSubmenuHoverTimerId, 90, nullptr);
        InvalidateRect(target->hwnd, nullptr, FALSE);
      }
    }
    return 0;
  }
  case WM_MOUSEMOVE: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    if (GetCapture() == hwnd) {
      // Press-drag across levels: capture keeps delivering moves to
      // the level where the press started, even over a submenu.
      // Recomputing this level's hover from those coordinates would
      // clear it and arm the submenu timer with -1, closing the
      // submenu mid-drag. Leave hover/pending state untouched while
      // the cursor is over a different level; WM_LBUTTONUP resolves
      // the level actually under the cursor.
      POINT ptScreen = pt;
      MapWindowPoints(hwnd, nullptr, &ptScreen, 1);
      for (const auto &level : st.levels) {
        if (!level || !level->hwnd || level->hwnd == hwnd) {
          continue;
        }
        RECT rc{};
        GetWindowRect(level->hwnd, &rc);
        if (PtInRect(&rc, ptScreen)) {
          return 0;
        }
      }
    }
    pt.y += lvl->scrollOffset;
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
  case WM_CAPTURECHANGED:
    // Capture taken by another window: the button-up will never
    // arrive here, so hover must not stick. Our own ReleaseCapture
    // in WM_LBUTTONUP reports no new capture window (lParam null);
    // hover then still names the row under the mouse (e.g. the
    // submenu parent just opened), so it must survive that re-entry.
    if (lParam != 0 && reinterpret_cast<HWND>(lParam) != hwnd &&
        (lvl->hoveredIdx != -1 || lvl->pressedIdx != -1)) {
      lvl->hoveredIdx = -1;
      lvl->pressedIdx = -1;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_CANCELMODE:
    if (lvl->hoveredIdx != -1 || lvl->pressedIdx != -1) {
      lvl->hoveredIdx = -1;
      lvl->pressedIdx = -1;
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  case WM_LBUTTONDOWN:
    // Capture on press (selection timing unchanged: still on
    // button-up) so the up reaches the menu even when released
    // outside it or over a different level, instead of leaking to
    // the window underneath and leaving hover stuck. SetCapture
    // neither activates this level nor moves keyboard focus, so the
    // root/submenu NOACTIVATE semantics are untouched.
    SetCapture(hwnd);
    // Pressed row paints surfaceActive until button-up, so the click
    // registers visually at press time, not only on release.
    {
      POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
      pt.y += lvl->scrollOffset;
      lvl->pressedIdx = -1;
      for (size_t i = 0; i < lvl->itemRects.size(); ++i) {
        if (!(*lvl->items)[i].separator && PtInRect(&lvl->itemRects[i], pt)) {
          lvl->pressedIdx = static_cast<int>(i);
          break;
        }
      }
      if (lvl->pressedIdx >= 0) {
        InvalidateRect(hwnd, nullptr, FALSE);
      }
    }
    return 0;
  case WM_LBUTTONUP: {
    POINT pt{.x = static_cast<short>(LOWORD(lParam)), .y = static_cast<short>(HIWORD(lParam))};
    // With press capture this up can arrive at the level where the
    // press started while the cursor sits over another level (or
    // outside every level). Resolve the deepest level actually
    // under the cursor in screen coordinates first.
    POINT ptScreen = pt;
    MapWindowPoints(hwnd, nullptr, &ptScreen, 1);
    MenuLevel *target = nullptr;
    for (const auto &level : st.levels) {
      if (!level || !level->hwnd) {
        continue;
      }
      RECT rc{};
      GetWindowRect(level->hwnd, &rc);
      if (PtInRect(&rc, ptScreen)) {
        target = level.get();
      }
    }
    // Snapshot the outcome, then release capture before acting on
    // it: opening a submenu can destroy deeper levels (possibly the
    // captured one), and selecting dismisses the whole menu, so
    // capture must already be gone by then. ReleaseCapture
    // synchronously sends WM_CAPTURECHANGED, which must not eat the
    // snapshot.
    int hitIdx = -1;
    UINT hitId = 0;
    bool hitHasChildren = false;
    if (target != nullptr) {
      POINT targetPt = ptScreen;
      MapWindowPoints(nullptr, target->hwnd, &targetPt, 1);
      targetPt.y += target->scrollOffset;
      for (size_t i = 0; i < target->itemRects.size(); ++i) {
        const auto &item = (*target->items)[i];
        if (item.separator || !PtInRect(&target->itemRects[i], targetPt)) {
          continue;
        }
        hitIdx = static_cast<int>(i);
        hitId = item.id;
        hitHasChildren = !item.children.empty();
        break;
      }
    }
    if (GetCapture() == hwnd) {
      ReleaseCapture();
    }
    for (const auto &level : st.levels) {
      if (level && level->pressedIdx != -1) {
        level->pressedIdx = -1;
        if (level->hwnd) {
          InvalidateRect(level->hwnd, nullptr, FALSE);
        }
      }
    }
    if (target != nullptr && hitIdx >= 0) {
      if (hitHasChildren) {
        OpenSubmenuIfNeeded(target, hitIdx);
      } else {
        st.selectedId = hitId;
        st.running = false;
      }
    }
    // Release outside every level (or on a separator/padding) keeps
    // the menu open, as before capture was taken; hover was already
    // recomputed by the captured WM_MOUSEMOVE stream.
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

      // Design system: card surface, rounded window region applied at
      // creation, same menu structure as before.
      SetDCBrushColor(hdc, pal.cardBg);
      FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
      draw::FillRoundRect(hdc, rc, draw::DpiScale(suborno::tsf::design::kRadiusMd, st.dpi),
                          pal.cardBg, pal.border, 1);

      SetBkMode(hdc, TRANSPARENT);
      HFONT oldF = static_cast<HFONT>(SelectObject(hdc, st.font));

      const int gutterW = draw::DpiScale(28, st.dpi);
      const int arrowW = draw::DpiScale(20, st.dpi);
      const int rItem = draw::DpiScale(suborno::tsf::design::kRadiusSm, st.dpi);

      for (size_t i = 0; i < lvl->items->size(); ++i) {
        const auto &item = (*lvl->items)[i];
        const RECT ir = VisibleRowRect(*lvl, i);
        if (ir.bottom <= 0 || ir.top >= lvl->height) {
          continue;
        }
        if (item.header) {
          // Brand header: red/green logo + name, divider underneath.
          RECT logoRc{.left = ir.left + draw::DpiScale(4, st.dpi),
                      .top = ir.top + draw::DpiScale(4, st.dpi),
                      .right = ir.left + draw::DpiScale(26, st.dpi),
                      .bottom = ir.bottom - draw::DpiScale(4, st.dpi)};
          draw::DrawSubornoLogo(hdc, logoRc, true, pal);
          SetTextColor(hdc, pal.textPrimary);
          RECT headRc{.left = ir.left + draw::DpiScale(32, st.dpi),
                      .top = ir.top,
                      .right = ir.right,
                      .bottom = ir.bottom};
          DrawTextW(hdc, item.text.c_str(), -1, &headRc,
                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
          HPEN hp = CreatePen(PS_SOLID, 1, pal.subtleBorder);
          HPEN hop = static_cast<HPEN>(SelectObject(hdc, hp));
          MoveToEx(hdc, ir.left + draw::DpiScale(4, st.dpi), ir.bottom - 1, nullptr);
          LineTo(hdc, ir.right - draw::DpiScale(4, st.dpi), ir.bottom - 1);
          SelectObject(hdc, hop);
          DeleteObject(hp);
          continue;
        }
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
        const bool pressed = (static_cast<int>(i) == lvl->pressedIdx);
        if (pressed) {
          draw::FillRoundRect(hdc, ir, rItem, pal.surfaceActive, pal.surfaceActive, 0);
        }
        if ((item.checked || item.radio) && !hovered) {
          // Selected layout/theme row: soft surface tint, green tick.
          draw::FillRoundRect(hdc, ir, rItem, pal.surfaceBg, pal.surfaceBg, 0);
        }
        if (hovered && !pressed) {
          draw::FillRoundRect(hdc, ir, rItem, pal.surfaceHover, pal.surfaceHover, 0);
          // Keyboard focus ring (BUG-008): accent outline so the focused
          // row is distinguishable from a merely hovered one.
          if (st.keyboardNav && !st.levels.empty() && st.levels.back().get() == lvl) {
            HPEN ringPen =
                CreatePen(PS_SOLID, std::max(1, draw::DpiScale(2, st.dpi)), pal.focusRing);
            HPEN oldRingPen = static_cast<HPEN>(SelectObject(hdc, ringPen));
            HBRUSH oldRingBr = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(NULL_BRUSH)));
            RoundRect(hdc, ir.left, ir.top, ir.right, ir.bottom, rItem * 2, rItem * 2);
            SelectObject(hdc, oldRingBr);
            SelectObject(hdc, oldRingPen);
            DeleteObject(ringPen);
          }
        }

        // Row icon in the left gutter (keyboard for layouts, "A" for
        // English); the selected-row check mark sits at the right
        // edge, matching the reference menu.
        if (item.icon == ThemedMenuIcon::Keyboard) {
          RECT kRc{.left = ir.left + draw::DpiScale(5, st.dpi),
                   .top = ir.top + draw::DpiScale(8, st.dpi),
                   .right = ir.left + gutterW - draw::DpiScale(3, st.dpi),
                   .bottom = ir.bottom - draw::DpiScale(8, st.dpi)};
          draw::FillRoundRect(hdc, kRc, draw::DpiScale(3, st.dpi), pal.surfaceBg, pal.textSecondary,
                              1);
          const int dot = std::max(2, draw::DpiScale(2, st.dpi));
          SetDCBrushColor(hdc, pal.textSecondary);
          for (int row = 0; row < 2; ++row) {
            for (int col = 0; col < 4; ++col) {
              const int dx = kRc.left + draw::DpiScale(3 + col * 4, st.dpi);
              const int dy = kRc.top + draw::DpiScale(3 + row * 5, st.dpi);
              RECT dotRc{.left = dx, .top = dy, .right = dx + dot, .bottom = dy + dot};
              FillRect(hdc, &dotRc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            }
          }
        } else if (item.icon == ThemedMenuIcon::English) {
          SetTextColor(hdc, pal.danger);
          RECT aRc{.left = ir.left, .top = ir.top, .right = ir.left + gutterW, .bottom = ir.bottom};
          DrawTextW(hdc, L"A", 1, &aRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        if (item.checked || item.radio) {
          const int tickW = draw::DpiScale(22, st.dpi);
          RECT tRc{.left = ir.right - arrowW - tickW,
                   .top = ir.top + draw::DpiScale(3, st.dpi),
                   .right = ir.right - arrowW,
                   .bottom = ir.bottom - draw::DpiScale(3, st.dpi)};
          draw::DrawCheckmark(hdc, tRc, pal.accent);
        }

        SetTextColor(hdc, pal.textPrimary);
        RECT textRc{.left = ir.left + gutterW + draw::DpiScale(4, st.dpi),
                    .top = ir.top,
                    .right = ir.right - arrowW -
                             ((item.checked || item.radio) ? draw::DpiScale(22, st.dpi) : 0),
                    .bottom = ir.bottom};
        DrawTextW(hdc, item.text.c_str(), -1, &textRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        if (!item.children.empty()) {
          RECT chevRc{
              .left = ir.right - arrowW, .top = ir.top, .right = ir.right, .bottom = ir.bottom};
          draw::DrawChevronRight(hdc, chevRc, pal.textSecondary);
        }
      }

      // Scroll affordance: small triangles at the edge that still has
      // hidden rows, like native menus.
      if (MaxScrollOffset(*lvl) > 0) {
        const int cx = lvl->width / 2;
        const int triW = draw::DpiScale(5, st.dpi);
        const int triH = draw::DpiScale(4, st.dpi);
        const int inset = draw::DpiScale(3, st.dpi);
        HBRUSH triBr = CreateSolidBrush(pal.textSecondary);
        HPEN oldTriPen = static_cast<HPEN>(SelectObject(hdc, GetStockObject(NULL_PEN)));
        HBRUSH oldTriBr = static_cast<HBRUSH>(SelectObject(hdc, triBr));
        if (lvl->scrollOffset > 0) {
          const POINT pts[3] = {{cx - triW, inset + triH}, {cx + triW, inset + triH}, {cx, inset}};
          Polygon(hdc, pts, 3);
        }
        if (lvl->scrollOffset < MaxScrollOffset(*lvl)) {
          const int base = lvl->height - inset;
          const POINT pts[3] = {{cx - triW, base - triH}, {cx + triW, base - triH}, {cx, base}};
          Polygon(hdc, pts, 3);
        }
        SelectObject(hdc, oldTriBr);
        SelectObject(hdc, oldTriPen);
        DeleteObject(triBr);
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

// DPI of the monitor the menu opens on, which is not always the
// owner's monitor (tray on a secondary display, Topbar dragged across).
// GetDpiForMonitor lives in shcore.dll, which this target does not
// link; resolve it dynamically and fall back to the owner DPI.
UINT AnchorMonitorDpi(POINT anchor, UINT fallback) {
  using GetDpiForMonitorFn = HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
  static const GetDpiForMonitorFn getDpiForMonitor = []() -> GetDpiForMonitorFn {
    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    if (!shcore) {
      return nullptr;
    }
    return reinterpret_cast<GetDpiForMonitorFn>(
        reinterpret_cast<void *>(GetProcAddress(shcore, "GetDpiForMonitor")));
  }();
  if (getDpiForMonitor) {
    HMONITOR hMon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    UINT dpiX = 0;
    UINT dpiY = 0;
    // MDT_EFFECTIVE_DPI = 0.
    if (hMon && SUCCEEDED(getDpiForMonitor(hMon, 0, &dpiX, &dpiY)) && dpiX != 0) {
      return dpiX;
    }
  }
  return fallback;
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
  st.dpi = AnchorMonitorDpi(anchor, owner ? GetDpiForWindow(owner) : 96);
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

  const bool foregroundOk =
      SetForegroundWindow(root->hwnd) != FALSE && GetForegroundWindow() == root->hwnd;
  if (!foregroundOk) {
    // Foreground lock refused (no fresh input event for this process).
    // Do not silently swallow the menu: it is topmost and mouse-usable,
    // and the outside-click poll below still dismisses it. Keyboard
    // navigation is unavailable until the user clicks the menu (which
    // activates it), and there is no foreground to hand back.
    st.restoreForegroundOnDismiss = false;
  } else {
    SetFocus(root->hwnd);
  }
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
      IsWindow(previousForeground) && IsWindowVisible(previousForeground)) {
    // Hand foreground back to whoever had it before the menu (the
    // user's app, or Settings for a dropdown). Failure is harmless:
    // Windows then picks the next window itself.
    SetForegroundWindow(previousForeground);
  }
  if (st.font) {
    DeleteObject(st.font);
  }
  return st.selectedId;
}

} // namespace suborno::app
