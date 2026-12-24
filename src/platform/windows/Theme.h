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
  COLORREF wrenchColor = 0;
  // Disabled controls (idle-dimming sliders, offline SyncType copy):
  // a flatter surface and muted text so the state reads at a glance
  // without relying on the label alone. Values are derived per theme
  // (surfaceBg/textSecondary blended toward windowBg).
  COLORREF surfaceDisabled = 0;
  COLORREF textDisabled = 0;
  bool isDark = false;
};

// Accent contrast (WCAG AA, normal text >= 4.5:1 for accentText on
// accent): dark themes keep their bright accent and use dark
// on-accent text (the Glass pattern), light themes use a darker
// accent with white text. Verified ratios: Default 5.00, Air 6.72,
// Blue 4.85, Classic 5.94, Cream 5.17, Glass 8.32, Light 5.17,
// Mist 5.17, Pearl 6.29, Silk 5.98. Guarded by
// tests/unit/theme/test_theme_contrast.cpp.
inline const ThemePalette &GetThemePalette(suborno::engine::ThemeId id) noexcept {
  using suborno::engine::ThemeId;
  static constexpr ThemePalette kDefault{.windowBg = RGB(32, 32, 32),
                                         .cardBg = RGB(38, 38, 38),
                                         .surfaceBg = RGB(46, 46, 46),
                                         .surfaceHover = RGB(62, 62, 62),
                                         .surfaceActive = RGB(68, 68, 68),
                                         .accent = RGB(66, 133, 244),
                                         .accentText = RGB(16, 24, 36),
                                         .border = RGB(72, 72, 72),
                                         .subtleBorder = RGB(52, 52, 52),
                                         .textPrimary = RGB(244, 244, 245),
                                         .textSecondary = RGB(168, 168, 174),
                                         .checkBoxBg = RGB(38, 38, 38),
                                         .checkBoxBorder = RGB(98, 98, 102),
                                         .checkTick = RGB(244, 244, 245),
                                         .sliderTrack = RGB(56, 56, 58),
                                         .sliderThumb = RGB(248, 248, 250),
                                         .wrenchColor = RGB(230, 106, 44),
                                         .surfaceDisabled = RGB(39, 39, 39),
                                         .textDisabled = RGB(120, 120, 124),
                                         .isDark = true};
  static constexpr ThemePalette kAir{.windowBg = RGB(30, 36, 46),
                                     .cardBg = RGB(37, 45, 58),
                                     .surfaceBg = RGB(46, 56, 72),
                                     .surfaceHover = RGB(60, 74, 94),
                                     .surfaceActive = RGB(68, 84, 106),
                                     .accent = RGB(79, 163, 247),
                                     .accentText = RGB(16, 24, 36),
                                     .border = RGB(76, 92, 114),
                                     .subtleBorder = RGB(54, 66, 84),
                                     .textPrimary = RGB(240, 245, 252),
                                     .textSecondary = RGB(166, 180, 198),
                                     .checkBoxBg = RGB(38, 46, 60),
                                     .checkBoxBorder = RGB(96, 114, 140),
                                     .checkTick = RGB(240, 245, 252),
                                     .sliderTrack = RGB(62, 76, 96),
                                     .sliderThumb = RGB(244, 248, 255),
                                     .wrenchColor = RGB(240, 128, 64),
                                     .surfaceDisabled = RGB(38, 46, 59),
                                     .textDisabled = RGB(118, 130, 145),
                                     .isDark = true};
  static constexpr ThemePalette kBlue{.windowBg = RGB(20, 30, 50),
                                      .cardBg = RGB(26, 40, 66),
                                      .surfaceBg = RGB(34, 52, 86),
                                      .surfaceHover = RGB(46, 70, 114),
                                      .surfaceActive = RGB(54, 82, 132),
                                      .accent = RGB(59, 130, 246),
                                      .accentText = RGB(16, 24, 36),
                                      .border = RGB(64, 92, 140),
                                      .subtleBorder = RGB(44, 66, 104),
                                      .textPrimary = RGB(240, 246, 255),
                                      .textSecondary = RGB(164, 184, 214),
                                      .checkBoxBg = RGB(28, 42, 70),
                                      .checkBoxBorder = RGB(82, 116, 170),
                                      .checkTick = RGB(240, 246, 255),
                                      .sliderTrack = RGB(48, 72, 116),
                                      .sliderThumb = RGB(245, 249, 255),
                                      .wrenchColor = RGB(245, 130, 58),
                                      .surfaceDisabled = RGB(27, 41, 68),
                                      .textDisabled = RGB(114, 130, 157),
                                      .isDark = true};
  static constexpr ThemePalette kClassic{.windowBg = RGB(40, 42, 44),
                                         .cardBg = RGB(48, 50, 53),
                                         .surfaceBg = RGB(58, 60, 64),
                                         .surfaceHover = RGB(74, 76, 82),
                                         .surfaceActive = RGB(82, 85, 90),
                                         .accent = RGB(38, 166, 154),
                                         .accentText = RGB(16, 24, 36),
                                         .border = RGB(88, 92, 96),
                                         .subtleBorder = RGB(66, 68, 72),
                                         .textPrimary = RGB(242, 244, 246),
                                         .textSecondary = RGB(176, 180, 184),
                                         .checkBoxBg = RGB(48, 50, 53),
                                         .checkBoxBorder = RGB(112, 116, 122),
                                         .checkTick = RGB(242, 244, 246),
                                         .sliderTrack = RGB(72, 75, 80),
                                         .sliderThumb = RGB(248, 250, 252),
                                         .wrenchColor = RGB(235, 114, 52),
                                         .surfaceDisabled = RGB(49, 51, 54),
                                         .textDisabled = RGB(128, 132, 135),
                                         .isDark = true};
  static constexpr ThemePalette kCream{.windowBg = RGB(246, 241, 231),
                                       .cardBg = RGB(253, 250, 243),
                                       .surfaceBg = RGB(241, 234, 220),
                                       .surfaceHover = RGB(229, 220, 202),
                                       .surfaceActive = RGB(220, 210, 190),
                                       .accent = RGB(37, 99, 235),
                                       .accentText = RGB(255, 255, 255),
                                       .border = RGB(206, 196, 176),
                                       .subtleBorder = RGB(224, 216, 200),
                                       .textPrimary = RGB(42, 36, 30),
                                       .textSecondary = RGB(114, 104, 92),
                                       .checkBoxBg = RGB(255, 253, 249),
                                       .checkBoxBorder = RGB(172, 160, 140),
                                       .checkTick = RGB(42, 36, 30),
                                       .sliderTrack = RGB(212, 202, 184),
                                       .sliderThumb = RGB(37, 99, 235),
                                       .wrenchColor = RGB(216, 94, 34),
                                       .surfaceDisabled = RGB(244, 238, 226),
                                       .textDisabled = RGB(160, 152, 141),
                                       .isDark = false};
  static constexpr ThemePalette kGlass{.windowBg = RGB(24, 27, 34),
                                       .cardBg = RGB(31, 35, 44),
                                       .surfaceBg = RGB(40, 45, 56),
                                       .surfaceHover = RGB(54, 61, 76),
                                       .surfaceActive = RGB(62, 70, 88),
                                       .accent = RGB(56, 189, 248),
                                       .accentText = RGB(16, 24, 36),
                                       .border = RGB(72, 82, 102),
                                       .subtleBorder = RGB(48, 55, 68),
                                       .textPrimary = RGB(242, 246, 252),
                                       .textSecondary = RGB(164, 174, 190),
                                       .checkBoxBg = RGB(32, 37, 47),
                                       .checkBoxBorder = RGB(88, 98, 120),
                                       .checkTick = RGB(242, 246, 252),
                                       .sliderTrack = RGB(54, 62, 78),
                                       .sliderThumb = RGB(245, 248, 255),
                                       .wrenchColor = RGB(240, 120, 56),
                                       .surfaceDisabled = RGB(32, 36, 45),
                                       .textDisabled = RGB(115, 123, 135),
                                       .isDark = true};
  static constexpr ThemePalette kLight{.windowBg = RGB(243, 244, 246),
                                       .cardBg = RGB(255, 255, 255),
                                       .surfaceBg = RGB(236, 238, 242),
                                       .surfaceHover = RGB(224, 228, 234),
                                       .surfaceActive = RGB(214, 220, 228),
                                       .accent = RGB(37, 99, 235),
                                       .accentText = RGB(255, 255, 255),
                                       .border = RGB(208, 212, 220),
                                       .subtleBorder = RGB(226, 230, 236),
                                       .textPrimary = RGB(24, 24, 27),
                                       .textSecondary = RGB(100, 108, 118),
                                       .checkBoxBg = RGB(255, 255, 255),
                                       .checkBoxBorder = RGB(168, 174, 184),
                                       .checkTick = RGB(24, 24, 27),
                                       .sliderTrack = RGB(212, 216, 224),
                                       .sliderThumb = RGB(37, 99, 235),
                                       .wrenchColor = RGB(220, 96, 36),
                                       .surfaceDisabled = RGB(240, 241, 244),
                                       .textDisabled = RGB(150, 156, 163),
                                       .isDark = false};
  static constexpr ThemePalette kMist{.windowBg = RGB(234, 240, 246),
                                      .cardBg = RGB(247, 250, 253),
                                      .surfaceBg = RGB(225, 233, 242),
                                      .surfaceHover = RGB(210, 222, 234),
                                      .surfaceActive = RGB(198, 212, 228),
                                      .accent = RGB(37, 99, 235),
                                      .accentText = RGB(255, 255, 255),
                                      .border = RGB(194, 206, 220),
                                      .subtleBorder = RGB(216, 226, 236),
                                      .textPrimary = RGB(26, 36, 48),
                                      .textSecondary = RGB(96, 112, 130),
                                      .checkBoxBg = RGB(248, 251, 254),
                                      .checkBoxBorder = RGB(156, 172, 190),
                                      .checkTick = RGB(26, 36, 48),
                                      .sliderTrack = RGB(200, 212, 226),
                                      .sliderThumb = RGB(37, 99, 235),
                                      .wrenchColor = RGB(220, 98, 38),
                                      .surfaceDisabled = RGB(230, 236, 244),
                                      .textDisabled = RGB(144, 157, 171),
                                      .isDark = false};
  static constexpr ThemePalette kPearl{.windowBg = RGB(248, 247, 245),
                                       .cardBg = RGB(255, 255, 255),
                                       .surfaceBg = RGB(240, 238, 234),
                                       .surfaceHover = RGB(228, 225, 220),
                                       .surfaceActive = RGB(218, 214, 208),
                                       .accent = RGB(79, 70, 229),
                                       .accentText = RGB(255, 255, 255),
                                       .border = RGB(214, 210, 204),
                                       .subtleBorder = RGB(232, 229, 224),
                                       .textPrimary = RGB(32, 30, 28),
                                       .textSecondary = RGB(112, 108, 102),
                                       .checkBoxBg = RGB(255, 255, 255),
                                       .checkBoxBorder = RGB(178, 174, 168),
                                       .checkTick = RGB(32, 30, 28),
                                       .sliderTrack = RGB(218, 214, 208),
                                       .sliderThumb = RGB(79, 70, 229),
                                       .wrenchColor = RGB(224, 98, 40),
                                       .surfaceDisabled = RGB(244, 242, 240),
                                       .textDisabled = RGB(160, 157, 152),
                                       .isDark = false};
  static constexpr ThemePalette kSilk{.windowBg = RGB(36, 33, 44),
                                      .cardBg = RGB(45, 41, 55),
                                      .surfaceBg = RGB(56, 51, 68),
                                      .surfaceHover = RGB(72, 66, 88),
                                      .surfaceActive = RGB(82, 75, 100),
                                      .accent = RGB(129, 140, 248),
                                      .accentText = RGB(16, 24, 36),
                                      .border = RGB(86, 78, 104),
                                      .subtleBorder = RGB(64, 58, 78),
                                      .textPrimary = RGB(244, 242, 250),
                                      .textSecondary = RGB(178, 172, 196),
                                      .checkBoxBg = RGB(46, 42, 56),
                                      .checkBoxBorder = RGB(108, 98, 130),
                                      .checkTick = RGB(244, 242, 250),
                                      .sliderTrack = RGB(70, 64, 86),
                                      .sliderThumb = RGB(248, 246, 255),
                                      .wrenchColor = RGB(238, 118, 56),
                                      .surfaceDisabled = RGB(46, 42, 56),
                                      .textDisabled = RGB(128, 123, 143),
                                      .isDark = true};

  switch (id) {
  case ThemeId::Air:
    return kAir;
  case ThemeId::Blue:
    return kBlue;
  case ThemeId::Classic:
    return kClassic;
  case ThemeId::Cream:
    return kCream;
  case ThemeId::Glass:
    return kGlass;
  case ThemeId::Light:
    return kLight;
  case ThemeId::Mist:
    return kMist;
  case ThemeId::Pearl:
    return kPearl;
  case ThemeId::Silk:
    return kSilk;
  case ThemeId::Default:
  default:
    return kDefault;
  }
}

} // namespace suborno::tsf
