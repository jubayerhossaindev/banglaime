// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../core/common/Types.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace suborno::tsf {

// Suborno design system (owner decision 2026-12-25): one token set for
// every surface -- Top Bar, layout menu, Settings, candidate, OSK,
// Welcome, About -- in exactly three themes: Light, Dark, Green. The
// structure of every window is unchanged; only the skin is modern.
// Token order is a contract: tests/unit/theme/test_theme_contrast.cpp
// parses these literals and checks accentText on accent (6th/7th RGB)
// plus textPrimary on windowBg/cardBg for WCAG AA >= 4.5:1.
struct ThemePalette {
  COLORREF windowBg = 0;
  COLORREF cardBg = 0;
  COLORREF surfaceBg = 0;
  COLORREF surfaceHover = 0;
  COLORREF surfaceActive = 0;
  COLORREF accent = 0;
  COLORREF accentText = 0;
  COLORREF border = 0;
  COLORREF subtleBorder = 0;
  COLORREF textPrimary = 0;
  COLORREF textSecondary = 0;
  COLORREF checkBoxBg = 0;
  COLORREF checkBoxBorder = 0;
  COLORREF checkTick = 0;
  COLORREF sliderTrack = 0;
  COLORREF sliderThumb = 0;
  // Legacy name kept for call-site stability; now the gear/settings
  // icon colour (no more orange wrench).
  COLORREF wrenchColor = 0;
  COLORREF surfaceDisabled = 0;
  COLORREF textDisabled = 0;
  // Brand + component tokens.
  COLORREF brandRed = 0;   // logo red half, English/danger text
  COLORREF brandGreen = 0; // logo green half
  COLORREF danger = 0;     // English mode label, destructive text
  COLORREF keyBg = 0;      // OSK key face
  COLORREF keyBorder = 0;  // OSK key outline
  COLORREF keyText = 0;    // OSK main letter
  COLORREF keySubText = 0; // OSK corner Bangla letter
  COLORREF selectedBg = 0; // candidate/menu selected row
  COLORREF selectedText = 0;
  COLORREF focusRing = 0;
  bool isDark = false;
};

// Spacing / radius / size tokens (96-DPI logical pixels). Every window
// draws from these instead of inventing its own numbers.
namespace design {
inline constexpr int kSpaceXs = 4;
inline constexpr int kSpaceSm = 8;
inline constexpr int kSpaceMd = 12;
inline constexpr int kSpaceLg = 16;
inline constexpr int kSpaceXl = 24;
inline constexpr int kRadiusSm = 6;
inline constexpr int kRadiusMd = 10;
inline constexpr int kRadiusLg = 14;
inline constexpr int kRadiusPill = 999;
inline constexpr int kTopbarHeight = 40;
inline constexpr int kMenuRowHeight = 30;
inline constexpr int kCandidateRowHeight = 34;
inline constexpr int kMinTarget = 32;
} // namespace design

inline const ThemePalette &GetThemePalette(suborno::engine::ThemeId id) noexcept {
  using suborno::engine::ThemeId;
  // Light: pale-green card on a near-white Fluent surface (reference
  // installer cards), deep-green accent, red brand half.
  static constexpr ThemePalette kLight{.windowBg = RGB(247, 248, 247),
                                       .cardBg = RGB(233, 246, 236),
                                       .surfaceBg = RGB(238, 241, 238),
                                       .surfaceHover = RGB(226, 232, 226),
                                       .surfaceActive = RGB(212, 222, 212),
                                       .accent = RGB(11, 122, 67),
                                       .accentText = RGB(255, 255, 255),
                                       .border = RGB(216, 222, 218),
                                       .subtleBorder = RGB(232, 236, 232),
                                       .textPrimary = RGB(20, 32, 26),
                                       .textSecondary = RGB(84, 100, 90),
                                       .checkBoxBg = RGB(255, 255, 255),
                                       .checkBoxBorder = RGB(150, 164, 154),
                                       .checkTick = RGB(11, 90, 58),
                                       .sliderTrack = RGB(206, 216, 208),
                                       .sliderThumb = RGB(11, 122, 67),
                                       .wrenchColor = RGB(84, 100, 90),
                                       .surfaceDisabled = RGB(242, 244, 242),
                                       .textDisabled = RGB(148, 158, 150),
                                       .brandRed = RGB(198, 40, 40),
                                       .brandGreen = RGB(11, 122, 67),
                                       .danger = RGB(198, 40, 40),
                                       .keyBg = RGB(255, 255, 255),
                                       .keyBorder = RGB(221, 227, 222),
                                       .keyText = RGB(20, 32, 26),
                                       .keySubText = RGB(198, 40, 40),
                                       .selectedBg = RGB(11, 122, 67),
                                       .selectedText = RGB(255, 255, 255),
                                       .focusRing = RGB(11, 122, 67),
                                       .isDark = false};
  // Dark: near-black green-tinted surface, bright green accent with
  // dark on-accent text.
  static constexpr ThemePalette kDark{.windowBg = RGB(16, 22, 19),
                                      .cardBg = RGB(24, 33, 28),
                                      .surfaceBg = RGB(31, 42, 36),
                                      .surfaceHover = RGB(42, 56, 47),
                                      .surfaceActive = RGB(52, 70, 58),
                                      .accent = RGB(47, 191, 113),
                                      .accentText = RGB(6, 40, 26),
                                      .border = RGB(51, 65, 58),
                                      .subtleBorder = RGB(38, 50, 44),
                                      .textPrimary = RGB(242, 247, 243),
                                      .textSecondary = RGB(169, 189, 176),
                                      .checkBoxBg = RGB(24, 33, 28),
                                      .checkBoxBorder = RGB(96, 116, 104),
                                      .checkTick = RGB(232, 240, 233),
                                      .sliderTrack = RGB(52, 70, 58),
                                      .sliderThumb = RGB(47, 191, 113),
                                      .wrenchColor = RGB(169, 189, 176),
                                      .surfaceDisabled = RGB(22, 30, 26),
                                      .textDisabled = RGB(112, 128, 118),
                                      .brandRed = RGB(255, 107, 107),
                                      .brandGreen = RGB(47, 191, 113),
                                      .danger = RGB(255, 138, 128),
                                      .keyBg = RGB(34, 43, 38),
                                      .keyBorder = RGB(51, 65, 58),
                                      .keyText = RGB(242, 247, 243),
                                      // Brand red, not pale pink: 4.64:1 on keyBg.
                                      .keySubText = RGB(255, 85, 85),
                                      .selectedBg = RGB(47, 191, 113),
                                      .selectedText = RGB(6, 40, 26),
                                      .focusRing = RGB(47, 191, 113),
                                      .isDark = true};
  // Green: deep Bangladesh green surface, white text, bright accent.
  static constexpr ThemePalette kGreen{.windowBg = RGB(6, 64, 42),
                                       .cardBg = RGB(11, 90, 58),
                                       .surfaceBg = RGB(14, 107, 69),
                                       .surfaceHover = RGB(18, 128, 85),
                                       .surfaceActive = RGB(21, 145, 95),
                                       .accent = RGB(53, 208, 127),
                                       .accentText = RGB(4, 48, 30),
                                       .border = RGB(30, 122, 82),
                                       .subtleBorder = RGB(20, 100, 66),
                                       .textPrimary = RGB(255, 255, 255),
                                       .textSecondary = RGB(205, 235, 218),
                                       .checkBoxBg = RGB(11, 90, 58),
                                       .checkBoxBorder = RGB(110, 190, 150),
                                       .checkTick = RGB(255, 255, 255),
                                       .sliderTrack = RGB(21, 145, 95),
                                       .sliderThumb = RGB(53, 208, 127),
                                       .wrenchColor = RGB(205, 235, 218),
                                       .surfaceDisabled = RGB(9, 76, 50),
                                       .textDisabled = RGB(150, 200, 172),
                                       .brandRed = RGB(255, 138, 128),
                                       .brandGreen = RGB(53, 208, 127),
                                       .danger = RGB(255, 194, 187),
                                       // Deepened from the old mid-green: on that
                                       // mid-green no red reaches WCAG 4.5:1
                                       // (best ~3.0:1), so the corner legend
                                       // shipped pale pink. This face lets a
                                       // true red pass at 4.75:1.
                                       .keyBg = RGB(8, 62, 39),
                                       .keyBorder = RGB(30, 122, 82),
                                       .keyText = RGB(255, 255, 255),
                                       .keySubText = RGB(255, 120, 120),
                                       .selectedBg = RGB(53, 208, 127),
                                       .selectedText = RGB(4, 48, 30),
                                       .focusRing = RGB(255, 255, 255),
                                       .isDark = true};

  switch (suborno::engine::MigrateTheme(id)) {
  case ThemeId::Light:
    return kLight;
  case ThemeId::Green:
    return kGreen;
  case ThemeId::Default:
  default:
    return kDark;
  }
}

} // namespace suborno::tsf
