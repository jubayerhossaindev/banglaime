// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room implementation: written from the public behaviour contract
// of the Suborno candidate list (numbered entries, mouse selection,
// DPI-aware sizing, MSAA/UIA notifications) and Microsoft Win32/TSF
// documentation. No third-party source was consulted.

#pragma once

#include "../../../../core/common/Types.h"
#include "Private.h"

#include <functional>
#include <string>
#include <vector>

namespace suborno::tsf {

struct CandidateAccessible; // MSAA/UIA provider, defined in the .cpp

// Popup list that presents the current composition candidates.
//
// One process-wide instance is shared by every text-service object in
// the DLL. The window never takes activation: it is a topmost tool
// window shown with SW_SHOWNOACTIVATE, so typing focus stays in the
// host application while the list is on screen.
class CandidateWindow {
public:
  using SelectCallback = std::function<void(size_t index)>;

  static CandidateWindow &GetInstance();

  BOOL Create(HWND parent = nullptr);
  void Destroy();
  void Show();
  void Hide();
  bool IsVisible() const noexcept {
    return shown_;
  }

  void ApplySettings(const suborno::engine::SettingsState &settings);
  // The handler typically captures its owning text-service instance.
  // This window is a process-wide singleton that outlives any one
  // instance, so the owner token lets that instance clear exactly its
  // own handler on Deactivate/destruction (ClearOnSelect) without
  // clobbering a handler another instance installed meanwhile.
  void SetOnSelect(SelectCallback callback, const void *owner = nullptr) {
    pickHandler_ = std::move(callback);
    pickOwner_ = owner;
  }
  void ClearOnSelect(const void *owner) {
    if (pickOwner_ == owner) {
      pickHandler_ = nullptr;
      pickOwner_ = nullptr;
    }
  }
  void SetCandidates(const std::vector<std::wstring> &candidates);
  void ClearCandidates();

  void SetSelectedIndex(int index);
  int GetSelectedIndex() const noexcept {
    return selection_;
  }
  size_t GetCandidateCount() const noexcept {
    return entries_.size();
  }
  std::wstring GetCandidate(size_t index) const;

  void SelectNext();
  void SelectPrev();

  // Accessibility provider support (MSAA simple children, bridged to
  // UIA List/ListItem with SelectionItem state): screen-space entry
  // bounds and the same pick path a mouse click takes.
  bool EntryScreenRect(size_t index, RECT &out) const noexcept;
  void PickEntry(size_t index);
  HWND WindowHandle() const noexcept {
    return window_;
  }

  // Anchor the popup next to the composition (or caret) rectangle.
  void MoveToComposition(TfEditCookie ec, ITfContext *pContext, ITfComposition *pComposition);

private:
  CandidateWindow() = default;
  ~CandidateWindow() {
    Destroy();
  }
  CandidateWindow(const CandidateWindow &) = delete;
  CandidateWindow &operator=(const CandidateWindow &) = delete;

  static LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
  LRESULT HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

  void Paint(HWND hwnd);
  // suggested is the WM_DPICHANGED lParam rect (nullptr from Show):
  // it anchors the popup on the new monitor even when the DPI value
  // itself is unchanged.
  void AdoptDpi(UINT dpi, const RECT *suggested = nullptr);
  void RebuildFont();
  void LayoutEntries(const RECT *anchor = nullptr);
  int EntryAtPoint(int x, int y) const noexcept;
  void AnnounceSelection() const;
  void Refresh() const;
  // Show animation (slide+fade). Show() only arms it (animPending_);
  // MoveToComposition() supplies the real target position right after
  // SetCandidates() in the same call stack, so the slide starts from
  // the caret anchor instead of the stale previous position.
  void StartShowAnimation(int targetX, int targetY);
  void StepShowAnimation();
  // Kills the timer and restores full opacity; snap moves the window
  // to the animation target (already-visible moves/new candidates).
  void FinishAnimation(bool snapToTarget);
  void SetAlpha(unsigned char alpha) const;

  HWND window_ = nullptr;
  bool classAcquired_ = false;
  HFONT font_ = nullptr;
  UINT dpi_ = 96;
  bool shown_ = false;

  std::vector<std::wstring> entries_;
  std::vector<RECT> entryRects_;
  int selection_ = 0;
  int hover_ = -1;
  int popupWidth_ = 160;
  int popupHeight_ = 64;

  suborno::engine::ThemeId theme_ = suborno::engine::ThemeId::Default;
  suborno::engine::CandidateOrientation orientation_ =
      suborno::engine::CandidateOrientation::Vertical;
  bool fixedHeight_ = false;
  bool osFont_ = true;
  bool followPointer_ = true;
  bool enabled_ = true;
  bool sliding_ = true;
  bool largeText_ = false;
  bool animPending_ = false;
  bool animating_ = false;
  unsigned long long animStartTick_ = 0;
  int animTargetX_ = 0;
  int animTargetY_ = 0;
  SelectCallback pickHandler_;
  const void *pickOwner_ = nullptr;
  CandidateAccessible *accessible_ = nullptr;
};

} // namespace suborno::tsf
