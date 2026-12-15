// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF CandidateWindow (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include "../../../../core/common/Types.h"
#include "Private.h"

#include <functional>
#include <string>
#include <vector>

namespace suborno::tsf {

class CandidateWindow {
public:
  using SelectCallback = std::function<void(size_t index)>;

  static CandidateWindow &GetInstance();

  BOOL Create(HWND parent = nullptr);
  void Destroy();
  void Show();
  void Hide();
  bool IsVisible() const noexcept {
    return visible_;
  }

  void ApplySettings(const suborno::engine::SettingsState &settings);
  void SetOnSelect(SelectCallback cb) {
    onSelect_ = std::move(cb);
  }
  void SetCandidates(const std::vector<std::wstring> &candidates);
  void ClearCandidates();

  void SetSelectedIndex(int index);
  int GetSelectedIndex() const noexcept {
    return selectedIndex_;
  }
  size_t GetCandidateCount() const noexcept {
    return candidates_.size();
  }
  std::wstring GetCandidate(size_t index) const;

  void SelectNext();
  void SelectPrev();

  void MoveToComposition(TfEditCookie ec, ITfContext *pContext, ITfComposition *pComposition);

private:
  CandidateWindow() = default;
  ~CandidateWindow() {
    Destroy();
  }

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
  void OnPaint(HWND hwnd);
  void OnDpiChanged(UINT newDpi);
  void RecalculateSize();
  void EnsureFontForDpi(UINT dpi);
  int ItemHeightForDpi(UINT dpi) const noexcept;
  int HitTest(int x, int y) const noexcept;

  HWND hwnd_ = nullptr;
  HFONT font_ = nullptr;
  UINT currentDpi_ = 96;
  std::vector<std::wstring> candidates_;
  std::vector<RECT> itemRects_;
  int selectedIndex_ = 0;
  int hoveredIndex_ = -1;
  bool visible_ = false;
  int width_ = 160;
  int height_ = 64;

  suborno::engine::ThemeId theme_ = suborno::engine::ThemeId::Default;
  suborno::engine::CandidateOrientation orientation_ =
      suborno::engine::CandidateOrientation::Vertical;
  bool fixedHeight_ = true;
  bool useOsDefaultFont_ = true;
  bool followMousePointer_ = true;
  bool showWindow_ = true;
  SelectCallback onSelect_;
};

} // namespace suborno::tsf
