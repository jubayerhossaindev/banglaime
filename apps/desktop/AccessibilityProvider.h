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

#include <functional>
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
  // Pattern state for virtual (owner-drawn) controls. The provider exposes
  // Toggle/SelectionItem/ExpandCollapse/RangeValue only when the matching
  // flag or control type says the control really has that semantics.
  // toggleable describes the control kind, not its current state: a
  // checkable control must set it whether checked or not, otherwise the
  // Toggle pattern appears and disappears with state (BUG-029). Producers
  // must not derive it from the checked value.
  bool toggleable = false;
  bool toggleState = false;
  bool selectable = false;
  bool isSelected = false;
  bool expandable = false;
  ExpandCollapseState expandState = ExpandCollapseState_Collapsed;
  double rangeValue = 0.0;
  double rangeMinimum = 0.0;
  double rangeMaximum = 0.0;
  double rangeSmallChange = 1.0;
  double rangeLargeChange = 10.0;
};

// Builds the window's current accessibility elements on demand. The
// provider calls this on every getter so state (toggle, selection,
// expand/collapse, range value, bounds, names) is live instead of a stale
// snapshot taken at WM_GETOBJECT time (BUG-006). The source is only invoked
// on the window's own thread; it must still guard against the window object
// having been destroyed (check IsWindow and GWLP_USERDATA identity) because
// a provider can outlive the window.
using AccessibilityElementSource = std::function<std::vector<AccessibilityElement>()>;

// Returns true only when hwnd received a UIA root-object request. The caller
// must return the supplied LRESULT directly from its window procedure.
bool HandleAccessibilityGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam,
                                  const std::wstring &windowName,
                                  const std::vector<AccessibilityElement> &elements,
                                  LRESULT &result) noexcept;
bool HandleAccessibilityGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam,
                                  const std::wstring &windowName, AccessibilityElementSource source,
                                  LRESULT &result) noexcept;

} // namespace suborno::app
