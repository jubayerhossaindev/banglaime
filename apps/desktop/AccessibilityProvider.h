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

#include <ole2.h>

#include <UIAutomation.h>

#include <string>
#include <vector>

namespace suborno::app {

struct AccessibilityElement {
  int id = 0;
  std::wstring name;
  RECT bounds{};
  CONTROLTYPEID controlType = UIA_ButtonControlTypeId;
  bool enabled = true;
  bool invoke = true;
  // Native HWND child; Windows supplies its built-in control patterns.
  HWND hwnd = nullptr;
  int labeledById = 0;
};

// Returns true only when hwnd received a UIA root-object request. The caller
// must return the supplied LRESULT directly from its window procedure.
bool HandleAccessibilityGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam,
                                  const std::wstring &windowName,
                                  const std::vector<AccessibilityElement> &elements,
                                  LRESULT &result) noexcept;

} // namespace suborno::app
