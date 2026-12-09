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

#include "../tsf/Theme.h"

namespace suborno::app {

struct ThemedMenuItem {
  UINT id = 0;
  std::wstring text;
  bool checked = false;
  bool radio = false;
  bool separator = false;
  std::vector<ThemedMenuItem> children;

  static ThemedMenuItem Separator() {
    ThemedMenuItem it;
    it.separator = true;
    return it;
  }
  static ThemedMenuItem Action(UINT idVal, std::wstring label, bool chk = false, bool rad = false) {
    ThemedMenuItem it;
    it.id = idVal;
    it.text = std::move(label);
    it.checked = chk;
    it.radio = rad;
    return it;
  }
  static ThemedMenuItem Submenu(std::wstring label, std::vector<ThemedMenuItem> sub) {
    ThemedMenuItem it;
    it.text = std::move(label);
    it.children = std::move(sub);
    return it;
  }
};

class ThemedMenu {
 public:
  // Displays a custom dark/themed cascading popup menu at anchor without stealing foreground focus.
  // Returns the chosen command ID or 0 if dismissed.
  static UINT Track(HINSTANCE hInst,
                    HWND owner,
                    POINT anchor,
                    const std::vector<ThemedMenuItem>& items,
                    const suborno::tsf::ThemePalette& pal,
                    bool alignBottom = false,
                    int minWidthPx = 0);
};

}  // namespace suborno::app
