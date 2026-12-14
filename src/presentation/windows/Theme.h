#pragma once

#include "../../core/common/Types.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace suborno::tsf {

struct ThemePalette {
  COLORREF windowBg;
  COLORREF cardBg;
  COLORREF surfaceBg;
  COLORREF surfaceHover;
  COLORREF surfaceActive;
  COLORREF accent;
  COLORREF accentText;
  COLORREF border;
  COLORREF subtleBorder;
  COLORREF textPrimary;
  COLORREF textSecondary;
  COLORREF checkBoxBg;
  COLORREF checkBoxBorder;
  COLORREF checkTick;
  COLORREF sliderTrack;
  COLORREF sliderThumb;
  COLORREF wrenchColor;
  bool isDark;
};

inline const ThemePalette &GetThemePalette(suborno::engine::ThemeId id) noexcept {
  using suborno::engine::ThemeId;
  static constexpr ThemePalette kDefault{RGB(32, 32, 32),    RGB(38, 38, 38),    RGB(46, 46, 46),
                                         RGB(62, 62, 62),    RGB(68, 68, 68),    RGB(66, 133, 244),
                                         RGB(255, 255, 255), RGB(72, 72, 72),    RGB(52, 52, 52),
                                         RGB(244, 244, 245), RGB(168, 168, 174), RGB(38, 38, 38),
                                         RGB(98, 98, 102),   RGB(244, 244, 245), RGB(56, 56, 58),
                                         RGB(248, 248, 250), RGB(230, 106, 44),  true};
  static constexpr ThemePalette kAir{RGB(30, 36, 46),    RGB(37, 45, 58),    RGB(46, 56, 72),
                                     RGB(60, 74, 94),    RGB(68, 84, 106),   RGB(79, 163, 247),
                                     RGB(255, 255, 255), RGB(76, 92, 114),   RGB(54, 66, 84),
                                     RGB(240, 245, 252), RGB(166, 180, 198), RGB(38, 46, 60),
                                     RGB(96, 114, 140),  RGB(240, 245, 252), RGB(62, 76, 96),
                                     RGB(244, 248, 255), RGB(240, 128, 64),  true};
  static constexpr ThemePalette kBlue{RGB(20, 30, 50),    RGB(26, 40, 66),    RGB(34, 52, 86),
                                      RGB(46, 70, 114),   RGB(54, 82, 132),   RGB(59, 130, 246),
                                      RGB(255, 255, 255), RGB(64, 92, 140),   RGB(44, 66, 104),
                                      RGB(240, 246, 255), RGB(164, 184, 214), RGB(28, 42, 70),
                                      RGB(82, 116, 170),  RGB(240, 246, 255), RGB(48, 72, 116),
                                      RGB(245, 249, 255), RGB(245, 130, 58),  true};
  static constexpr ThemePalette kClassic{RGB(40, 42, 44),    RGB(48, 50, 53),    RGB(58, 60, 64),
                                         RGB(74, 76, 82),    RGB(82, 85, 90),    RGB(38, 166, 154),
                                         RGB(255, 255, 255), RGB(88, 92, 96),    RGB(66, 68, 72),
                                         RGB(242, 244, 246), RGB(176, 180, 184), RGB(48, 50, 53),
                                         RGB(112, 116, 122), RGB(242, 244, 246), RGB(72, 75, 80),
                                         RGB(248, 250, 252), RGB(235, 114, 52),  true};
  static constexpr ThemePalette kCream{RGB(246, 241, 231), RGB(253, 250, 243), RGB(241, 234, 220),
                                       RGB(229, 220, 202), RGB(220, 210, 190), RGB(66, 133, 244),
                                       RGB(255, 255, 255), RGB(206, 196, 176), RGB(224, 216, 200),
                                       RGB(42, 36, 30),    RGB(114, 104, 92),  RGB(255, 253, 249),
                                       RGB(172, 160, 140), RGB(42, 36, 30),    RGB(212, 202, 184),
                                       RGB(66, 133, 244),  RGB(216, 94, 34),   false};
  static constexpr ThemePalette kGlass{RGB(24, 27, 34),    RGB(31, 35, 44),    RGB(40, 45, 56),
                                       RGB(54, 61, 76),    RGB(62, 70, 88),    RGB(56, 189, 248),
                                       RGB(16, 24, 36),    RGB(72, 82, 102),   RGB(48, 55, 68),
                                       RGB(242, 246, 252), RGB(164, 174, 190), RGB(32, 37, 47),
                                       RGB(88, 98, 120),   RGB(242, 246, 252), RGB(54, 62, 78),
                                       RGB(245, 248, 255), RGB(240, 120, 56),  true};
  static constexpr ThemePalette kLight{RGB(243, 244, 246), RGB(255, 255, 255), RGB(236, 238, 242),
                                       RGB(224, 228, 234), RGB(214, 220, 228), RGB(59, 130, 246),
                                       RGB(255, 255, 255), RGB(208, 212, 220), RGB(226, 230, 236),
                                       RGB(24, 24, 27),    RGB(100, 108, 118), RGB(255, 255, 255),
                                       RGB(168, 174, 184), RGB(24, 24, 27),    RGB(212, 216, 224),
                                       RGB(59, 130, 246),  RGB(220, 96, 36),   false};
  static constexpr ThemePalette kMist{RGB(234, 240, 246), RGB(247, 250, 253), RGB(225, 233, 242),
                                      RGB(210, 222, 234), RGB(198, 212, 228), RGB(37, 99, 235),
                                      RGB(255, 255, 255), RGB(194, 206, 220), RGB(216, 226, 236),
                                      RGB(26, 36, 48),    RGB(96, 112, 130),  RGB(248, 251, 254),
                                      RGB(156, 172, 190), RGB(26, 36, 48),    RGB(200, 212, 226),
                                      RGB(37, 99, 235),   RGB(220, 98, 38),   false};
  static constexpr ThemePalette kPearl{RGB(248, 247, 245), RGB(255, 255, 255), RGB(240, 238, 234),
                                       RGB(228, 225, 220), RGB(218, 214, 208), RGB(79, 109, 245),
                                       RGB(255, 255, 255), RGB(214, 210, 204), RGB(232, 229, 224),
                                       RGB(32, 30, 28),    RGB(112, 108, 102), RGB(255, 255, 255),
                                       RGB(178, 174, 168), RGB(32, 30, 28),    RGB(218, 214, 208),
                                       RGB(79, 109, 245),  RGB(224, 98, 40),   false};
  static constexpr ThemePalette kSilk{RGB(36, 33, 44),    RGB(45, 41, 55),    RGB(56, 51, 68),
                                      RGB(72, 66, 88),    RGB(82, 75, 100),   RGB(129, 140, 248),
                                      RGB(255, 255, 255), RGB(86, 78, 104),   RGB(64, 58, 78),
                                      RGB(244, 242, 250), RGB(178, 172, 196), RGB(46, 42, 56),
                                      RGB(108, 98, 130),  RGB(244, 242, 250), RGB(70, 64, 86),
                                      RGB(248, 246, 255), RGB(238, 118, 56),  true};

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
