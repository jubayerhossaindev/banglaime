// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "test_framework.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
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
  return 0.2126 * LinearChannel(rgb.r) + 0.7152 * LinearChannel(rgb.g) +
         0.0722 * LinearChannel(rgb.b);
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
  const std::string path = std::string(SUBORNO_SOURCE_DIR) + "/src/presentation/windows/Theme.h";
#else
  const std::string path = "src/presentation/windows/Theme.h";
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
  size_t pos = 0;
  while ((pos = text.find(marker, pos)) != std::string::npos) {
    const size_t open = text.find('{', pos);
    const size_t close = text.find("};", open);
    EXPECT_TRUE(open != std::string::npos && close != std::string::npos);
    const std::string body = text.substr(open, close - open);
    std::vector<Rgb> colors;
    size_t rgbPos = 0;
    while ((rgbPos = body.find("RGB(", rgbPos)) != std::string::npos) {
      int r = 0;
      int g = 0;
      int b = 0;
      EXPECT_TRUE(std::sscanf(body.c_str() + rgbPos, "RGB(%d, %d, %d)", &r, &g, &b) == 3);
      colors.push_back({r, g, b});
      rgbPos += 4;
    }
    palettes.push_back(colors);
    pos = close + 2;
  }
  return palettes;
}

} // namespace

SUBORNO_TEST(ThemeContrast, AccentTextMeetsWcagAaInEveryTheme) {
  const auto palettes = ParsePalettes(ReadThemeHeader());
  EXPECT_EQ(palettes.size(), std::size_t{10});
  for (const auto &palette : palettes) {
    // 17 original tokens + surfaceDisabled + textDisabled.
    EXPECT_EQ(palette.size(), std::size_t{19});
    const Rgb &accent = palette[5];
    const Rgb &accentText = palette[6];
    EXPECT_TRUE(ContrastRatio(accent, accentText) >= 4.5);
  }
}
