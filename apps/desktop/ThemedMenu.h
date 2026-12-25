// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <vector>

#include "Theme.h"

namespace suborno::app {

enum class ThemedMenuIcon { None, Keyboard, English };

struct ThemedMenuItem {
  UINT id = 0;
  std::wstring text;
  ThemedMenuIcon icon = ThemedMenuIcon::None;
  // Non-selectable brand header row (logo + name). separator stays
  // true so every existing navigation/hit-test/UIA skip path treats
  // it as non-interactive; only sizing and painting special-case it.
  bool header = false;
  bool checked = false;
  // Checkable describes the item kind, not its current state: a toggle item
  // must set it whether checked or not, otherwise the UIA Toggle pattern
  // appears and disappears with state (BUG-029). Use Toggle() to create
  // such items; never derive this from the checked value.
  bool checkable = false;
  bool radio = false;
  bool separator = false;
  std::vector<ThemedMenuItem> children;

  static ThemedMenuItem Header(std::wstring label) {
    ThemedMenuItem it;
    it.text = std::move(label);
    it.header = true;
    it.separator = true;
    return it;
  }
  static ThemedMenuItem Separator() {
    ThemedMenuItem it;
    it.separator = true;
    return it;
  }
  static ThemedMenuItem Action(UINT idVal, std::wstring label, bool chk = false, bool rad = false,
                               ThemedMenuIcon iconVal = ThemedMenuIcon::None) {
    ThemedMenuItem it;
    it.id = idVal;
    it.text = std::move(label);
    it.icon = iconVal;
    it.checked = chk;
    it.radio = rad;
    return it;
  }
  // Toggle (check mark) item: checkable regardless of the current checked
  // state, so the UIA Toggle pattern is always exposed (BUG-029).
  static ThemedMenuItem Toggle(UINT idVal, std::wstring label, bool chk) {
    ThemedMenuItem it;
    it.id = idVal;
    it.text = std::move(label);
    it.checked = chk;
    it.checkable = true;
    return it;
  }
  // True when any descendant row carries the selected tick. A submenu
  // parent (National, Probhat, Keyboard Layout, Quick Theme) hides
  // its selected child until opened, so the parent row must show the
  // tick itself; deriving it here means no call site can forget.
  // checked (not radio) keeps the parent out of the UIA
  // SelectionItem pattern: it is expandable, not selectable.
  static bool HasCheckedDescendant(const std::vector<ThemedMenuItem> &items) {
    for (const auto &child : items) {
      if (child.checked || child.radio || HasCheckedDescendant(child.children)) {
        return true;
      }
    }
    return false;
  }
  static ThemedMenuItem Submenu(std::wstring label, std::vector<ThemedMenuItem> sub,
                                ThemedMenuIcon iconVal = ThemedMenuIcon::None) {
    ThemedMenuItem it;
    it.text = std::move(label);
    it.icon = iconVal;
    it.checked = HasCheckedDescendant(sub);
    it.children = std::move(sub);
    return it;
  }
};

class ThemedMenu {
public:
  // Temporarily focuses the popup for keyboard navigation, then restores the previous foreground
  // window on keyboard/selection dismissal. Outside clicks are never redirected back.
  // Returns the chosen command ID or 0 if dismissed.
  static UINT Track(HINSTANCE hInst, HWND owner, POINT anchor,
                    const std::vector<ThemedMenuItem> &items, const suborno::tsf::ThemePalette &pal,
                    bool alignBottom = false, int minWidthPx = 0);
};

} // namespace suborno::app
