// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "test_framework.h"

#include "../../../src/core/common/Types.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

// Accent contrast guard: accentText on accent must meet WCAG AA for
// normal text (>= 4.5:1) in every theme. Theme.h itself needs
// windows.h, so this portable test parses the palette literals from
// the header text instead of including it. Token order in
// ThemePalette is the contract: accent is the 6th RGB literal and
// accentText the 7th in each palette initializer.

namespace {

struct Rgb {
  int r;
  int g;
  int b;
};

double LinearChannel(int value) {
  const double c = value / 255.0;
  return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double RelativeLuminance(const Rgb &rgb) {
  return (0.2126 * LinearChannel(rgb.r)) + (0.7152 * LinearChannel(rgb.g)) +
         (0.0722 * LinearChannel(rgb.b));
}

double ContrastRatio(const Rgb &a, const Rgb &b) {
  const double la = RelativeLuminance(a);
  const double lb = RelativeLuminance(b);
  const double lighter = la > lb ? la : lb;
  const double darker = la > lb ? lb : la;
  return (lighter + 0.05) / (darker + 0.05);
}

std::string ReadThemeHeader() {
#ifdef SUBORNO_SOURCE_DIR
  const std::string path = std::string(SUBORNO_SOURCE_DIR) + "/src/platform/windows/Theme.h";
#else
  const std::string path = "src/platform/windows/Theme.h";
#endif
  std::ifstream in(path);
  EXPECT_TRUE(in.is_open());
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// Extracts the RGB literals of every "static constexpr ThemePalette
// k<Name>{...};" initializer, in file order.
std::vector<std::vector<Rgb>> ParsePalettes(const std::string &text) {
  std::vector<std::vector<Rgb>> palettes;
  const std::string marker = "static constexpr ThemePalette k";
  std::size_t pos = 0;
  while ((pos = text.find(marker, pos)) != std::string::npos) {
    const std::size_t open = text.find('{', pos);
    const std::size_t close = text.find("};", open);
    EXPECT_TRUE(open != std::string::npos && close != std::string::npos);
    const std::string body = text.substr(open, close - open);
    std::vector<Rgb> colors;
    std::size_t rgbPos = 0;
    while ((rgbPos = body.find("RGB(", rgbPos)) != std::string::npos) {
      // Manual parse: std::sscanf is deprecated by the MSVC CRT
      // (C4996), which /WX turns into a Windows build failure.
      const char *cursor = body.c_str() + rgbPos + 4;
      const char *const end = body.c_str() + body.size();
      std::array<int, 3> channels{0, 0, 0};
      for (std::size_t i = 0; i < channels.size(); ++i) {
        while (cursor < end && *cursor == ' ') {
          ++cursor;
        }
        const auto parsed = std::from_chars(cursor, end, channels[i]);
        EXPECT_TRUE(parsed.ec == std::errc{} && channels[i] >= 0 && channels[i] <= 255);
        cursor = parsed.ptr;
        while (cursor < end && *cursor == ' ') {
          ++cursor;
        }
        EXPECT_TRUE(cursor < end && *cursor == (i < 2 ? ',' : ')'));
        ++cursor;
      }
      colors.push_back({.r = channels[0], .g = channels[1], .b = channels[2]});
      rgbPos += 4;
    }
    palettes.push_back(colors);
    pos = close + 2;
  }
  return palettes;
}

} // namespace

SUBORNO_TEST(ThemeContrast, EveryThemeMeetsWcagAa) {
  // Design system 2026-12-25: exactly three themes (Light, Dark,
  // Green). Every text/background pair a user reads must meet WCAG AA
  // for normal text (>= 4.5:1), not only the accent pair.
  const auto palettes = ParsePalettes(ReadThemeHeader());
  EXPECT_EQ(palettes.size(), std::size_t{3});
  for (const auto &palette : palettes) {
    EXPECT_EQ(palette.size(), std::size_t{29});
    const Rgb &windowBg = palette[0];
    const Rgb &cardBg = palette[1];
    const Rgb &accent = palette[5];
    const Rgb &accentText = palette[6];
    const Rgb &textPrimary = palette[9];
    const Rgb &textSecondary = palette[10];
    const Rgb &danger = palette[21];
    const Rgb &keyBg = palette[22];
    const Rgb &keyText = palette[24];
    const Rgb &keySubText = palette[25];
    const Rgb &surfaceBg = palette[2];
    const Rgb &surfaceHover = palette[3];
    const Rgb &selectedBg = palette[26];
    const Rgb &selectedText = palette[27];
    EXPECT_TRUE(ContrastRatio(accent, accentText) >= 4.5);
    EXPECT_TRUE(ContrastRatio(textPrimary, windowBg) >= 4.5);
    EXPECT_TRUE(ContrastRatio(textPrimary, cardBg) >= 4.5);
    EXPECT_TRUE(ContrastRatio(textSecondary, cardBg) >= 4.5);
    EXPECT_TRUE(ContrastRatio(danger, cardBg) >= 4.5);
    EXPECT_TRUE(ContrastRatio(keyText, keyBg) >= 4.5);
    EXPECT_TRUE(ContrastRatio(keySubText, keyBg) >= 4.5);
    // The OSK corner Bangla legend is brand red in every theme
    // (owner audit 2026-12-25): Dark/Green shipped pale pink
    // RGB(255, 194, 187), which reads pink, not red. Red-dominant
    // means the red channel clears green/blue by a wide margin;
    // pink fails this even though its contrast passes.
    EXPECT_TRUE(keySubText.r - keySubText.g >= 100);
    EXPECT_TRUE(keySubText.r - keySubText.b >= 100);
    EXPECT_TRUE(ContrastRatio(selectedText, selectedBg) >= 4.5);
    // Candidate popup pairs: number badge (textSecondary on the
    // surfaceBg chip in every state) and hovered row text.
    EXPECT_TRUE(ContrastRatio(textSecondary, surfaceBg) >= 4.5);
    EXPECT_TRUE(ContrastRatio(textPrimary, surfaceHover) >= 4.5);
  }
}

SUBORNO_TEST(ThemeContrast, StoredThemeBoundCoversEveryUserFacingTheme) {
  // Regression: Green (10) was rejected on load by a hard-coded
  // <= 9 bound in SettingsStore, so the Green theme never applied.
  for (const auto theme : suborno::engine::kUserFacingThemes) {
    EXPECT_TRUE(static_cast<std::uint32_t>(theme) <= suborno::engine::kMaxStoredThemeValue);
    EXPECT_TRUE(suborno::engine::MigrateTheme(theme) == theme);
  }
  EXPECT_EQ(suborno::engine::kUserFacingThemes.size(), std::size_t{3});
}
