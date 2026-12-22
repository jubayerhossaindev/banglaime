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
  void SetOnSelect(SelectCallback callback) {
    pickHandler_ = std::move(callback);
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
  void AdoptDpi(UINT dpi);
  void RebuildFont();
  void LayoutEntries();
  int EntryAtPoint(int x, int y) const noexcept;
  void AnnounceSelection() const;
  void Refresh() const;

  HWND window_ = nullptr;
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
  bool fixedHeight_ = true;
  bool osFont_ = true;
  bool followPointer_ = true;
  bool enabled_ = true;
  SelectCallback pickHandler_;
};

} // namespace suborno::tsf
