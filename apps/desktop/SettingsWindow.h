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

#include "../../src/core/common/Types.h"
#include "AppController.h"
#include "ThemeDraw.h"

#include <vector>

namespace suborno::app {

class SettingsWindow {
public:
  SettingsWindow(HINSTANCE hInst, IAppController *controller);
  ~SettingsWindow();

  void Show(HWND parent);
  void Destroy();
  void RefreshTheme(suborno::engine::ThemeId theme);
  HWND Hwnd() const noexcept {
    return hwnd_;
  }

private:
  enum class Tab { General = 0, Interface = 1, Topbar = 2, Input = 3, Help = 4 };

  struct ClickZone {
    RECT rc{};
    int id = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void OnDpiChanged(UINT newDpi, const RECT *suggested);
  void RebuildFonts();
  void BuildHitZones();
  void OnLButtonDown(POINT pt);
  // Keyboard focus model (BUG-008): virtual controls participate in a
  // Tab order (tabs, active-tab controls, Save, Cancel, Close) with a
  // visible focus ring and Enter/Space activation.
  void ActivateZone(int zoneId, const RECT &zoneRc);
  void MoveFocus(int direction);
  void SetFocusZone(int zoneId, bool keyboard);
  bool OnKeyDown(WPARAM key);
  void OnMouseMove(POINT pt);
  // Idle-dimming sliders are disabled while idle dimming is off:
  // painted with the disabled tokens, skipped by keyboard focus,
  // and reported enabled=false through UIA.
  bool IsZoneDisabled(int zoneId) const;
  void RefreshTooltips();
  void OnLButtonUp(POINT pt);
  // Recover a window that ended up (mostly) outside every monitor work
  // area — dragged off-screen, or its monitor was unplugged/resized —
  // without moving a position that is still fully visible, including
  // one straddling two monitors.
  void EnsureVisibleOnWorkArea();
  // Drop any in-progress window/slider drag and pressed look. Called on
  // capture loss (WM_CAPTURECHANGED/WM_CANCELMODE), deactivation and
  // before hiding/opening a dropdown so a stolen capture or focus loss
  // cannot leave the drag or pressed/hover look stuck. clearHover is
  // false only for this window's own ReleaseCapture re-entry
  // (WM_CAPTURECHANGED with no new capture window), where the mouse is
  // still over the zone and hover is still true.
  void CancelDragState(bool clearHover = true);
  // Clear pressed/hover/drag state and release any capture this window
  // owns before hiding, so no stale look or held capture survives into
  // the next Show(). Shared by Save (keep draft semantics: caller has
  // already applied) and HideDiscardingDraft (explicit discard).
  void HideWindow();
  // Explicit discard (Close/Cancel/Escape/WM_CLOSE): the next Show()
  // reloads persisted settings instead of reviving the abandoned draft.
  void HideDiscardingDraft();
  void UpdateSliderFromPoint(int zoneId, POINT pt);
  void OpenDropdown(int dropdownId, const RECT &boxRc);
  void RunHelpAction(int zoneId);
  void ExportSettings();
  void ImportSettings();
  std::wstring HelpPanelText() const;

  HINSTANCE hInst_ = nullptr;
  IAppController *controller_ = nullptr;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;
  int width_ = 660;
  int height_ = 510;

  HFONT fontUi_ = nullptr;
  HFONT fontTitle_ = nullptr;
  HFONT fontSmall_ = nullptr;

  Tab activeTab_ = Tab::General;
  suborno::engine::SettingsState draft_;
  bool draftAutoStart_ = false;
  // True once the user edits the draft. While dirty, Show() must not
  // reload persisted settings over the unsaved edits; only an explicit
  // Save (apply) or Close/Cancel/Escape (discard) clears it.
  bool draftDirty_ = false;
  bool updateDetailsOpen_ = false;
  std::wstring updateStatus_;
  int hoverZoneId_ = 0;
  int pressedZoneId_ = 0;
  draw::HoverTooltip tooltip_;
  int focusZoneId_ = 0;
  bool focusRingVisible_ = false;
  int openDropdownId_ = 0;
  int draggingSliderId_ = 0;
  bool draggingWindow_ = false;
  POINT dragStartCursor_{};
  POINT dragStartWin_{};

  int helpPage_ = 0; // 0 bug, 1 contact, 2 help, 3 privacy, 4 about
  std::vector<ClickZone> zones_;
};

} // namespace suborno::app
