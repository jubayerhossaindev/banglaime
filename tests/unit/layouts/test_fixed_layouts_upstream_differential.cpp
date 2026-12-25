// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// Differential verification against pinned upstream BornoTSF National/Probhat regex rules.

#include "FixedLayouts.h"
#include "Types.h"
#include "Unicode.h"
#include "test_framework.h"

#include <array>
#include <iostream>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using Rule = std::pair<std::wregex, std::wstring>;

std::string HexBytes(std::string_view bytes) {
  constexpr std::string_view kDigits = "0123456789abcdef";
  std::string result;
  result.reserve(bytes.size() * 3);
  for (const unsigned char byte : bytes) {
    if (!result.empty()) {
      result.push_back(' ');
    }
    const auto value = static_cast<unsigned int>(byte);
    result.push_back(kDigits[value >> 4U]);
    result.push_back(kDigits[value & 0x0FU]);
  }
  return result;
}

std::vector<Rule> GetNationalRules(bool isTraditional) {
  std::vector<Rule> rules = {
      {std::wregex(L"\""), L"`"},
      {std::wregex(L"~"), L"“"},
      {std::wregex(L"\\$"), L"৳"},
      {std::wregex(L"&"), L"ঁ"},
      {std::wregex(L"1"), L"১"},
      {std::wregex(L"2"), L"২"},
      {std::wregex(L"3"), L"৩"},
      {std::wregex(L"4"), L"৪"},
      {std::wregex(L"5"), L"৫"},
      {std::wregex(L"6"), L"৬"},
      {std::wregex(L"7"), L"৭"},
      {std::wregex(L"8"), L"৮"},
      {std::wregex(L"9"), L"৯"},
      {std::wregex(L"0"), L"০"},
      {std::wregex(L"\\\\"), L"ৎ"},
      {std::wregex(L"\\|"), L"ঃ"},
      {std::wregex(L"g“"), L"~‌"},
      {std::wregex(L"gg"), L"্‌"},
      {std::wregex(L"vZ"), L"র‍্য"},
      {std::wregex(L"g1"), L"৴"},
      {std::wregex(L"g!"), L"ঀ"},
      {std::wregex(L"g2"), L"৵"},
      {std::wregex(L"g3"), L"৶"},
      {std::wregex(L"g#"), L"ঽ"},
      {std::wregex(L"g4"), L"৷"},
      {std::wregex(L"g\\$"), L"৲"},
      {std::wregex(L"g5"), L"৸"},
      {std::wregex(L"g%"), L"ৄ"},
      {std::wregex(L"g6"), L"ৠ"},
      {std::wregex(L"g\\^"), L"ৠ"},
      {std::wregex(L"g7"), L"৺"},
      {std::wregex(L"g&"), L"ৼ"},
      {std::wregex(L"g8"), L"ৡ"},
      {std::wregex(L"g\\*"), L"ৣ"},
      {std::wregex(L"g9"), L"ঌ"},
      {std::wregex(L"g\\("), L"ৢ"},
      {std::wregex(L"g0"), L"৹"},
      {std::wregex(L"g\\)"), L"৽"},
      {std::wregex(L"g-"), L"×"},
      {std::wregex(L"g_"), L"÷"},
      {std::wregex(L"gG"), L"॥"},
      {std::wregex(L"g,"), L"ৰ"},
      {std::wregex(L"g\\."), L"ৱ"},
      {std::wregex(L"gf"), L"আ"},
      {std::wregex(L"gs"), L"উ"},
      {std::wregex(L"gx"), L"ো"},
      {std::wregex(L"gX"), L"ঔ"},
      {std::wregex(L"gc"), L"এ"},
      {std::wregex(L"gC"), L"ঐ"},
      {std::wregex(L"ga"), L"ঋ"},
      {std::wregex(L"gS"), L"ঊ"},
      {std::wregex(L"gd"), L"ই"},
      {std::wregex(L"gD"), L"ঈ"},
      {std::wregex(L"Ff"), L"আ"},
      {std::wregex(L"F"), L"অ"},
      {std::wregex(L"q"), L"ঙ"},
      {std::wregex(L"Q"), L"ং"},
      {std::wregex(L"w"), L"য"},
      {std::wregex(L"W"), L"য়"},
      {std::wregex(L"e"), L"ড"},
      {std::wregex(L"E"), L"ঢ"},
      {std::wregex(L"r"), L"প"},
      {std::wregex(L"R"), L"ফ"},
      {std::wregex(L"t"), L"ট"},
      {std::wregex(L"T"), L"ঠ"},
      {std::wregex(L"y"), L"চ"},
      {std::wregex(L"Y"), L"ছ"},
      {std::wregex(L"u"), L"জ"},
      {std::wregex(L"U"), L"ঝ"},
      {std::wregex(L"i"), L"হ"},
      {std::wregex(L"I"), L"ঞ"},
      {std::wregex(L"o"), L"গ"},
      {std::wregex(L"O"), L"ঘ"},
      {std::wregex(L"p"), L"ড়"},
      {std::wregex(L"P"), L"ঢ়"},
      {std::wregex(L"h"), L"ব"},
      {std::wregex(L"H"), L"ভ"},
      {std::wregex(L"j"), L"ক"},
      {std::wregex(L"J"), L"খ"},
      {std::wregex(L"k"), L"ত"},
      {std::wregex(L"K"), L"থ"},
      {std::wregex(L"l"), L"দ"},
      {std::wregex(L"L"), L"ধ"},
      {std::wregex(L"v"), L"র"},
      {std::wregex(L"V"), L"ল"},
      {std::wregex(L"b"), L"ন"},
      {std::wregex(L"B"), L"ণ"},
      {std::wregex(L"n"), L"স"},
      {std::wregex(L"N"), L"ষ"},
      {std::wregex(L"m"), L"ম"},
      {std::wregex(L"M"), L"শ"},
      {std::wregex(L"sz"), L"্রু"},
      {std::wregex(L"Sz"), L"্রূ"},
      {std::wregex(L"z"), L"্র"},
      {std::wregex(L"SZ"), L"্যূ"},
      {std::wregex(L"sZ"), L"্যু"},
      {std::wregex(L"Z"), L"্য"},
      {std::wregex(L"G"), L"।"},
      {std::wregex(L"g"), L"্"},
      {std::wregex(L"([dcC][ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])A"), L"র্$1"},
      {std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])A"), L"র্$1"},
      {std::wregex(L"([ক-হড়ঢ়য়])A"), L"র্$1"},
      {std::wregex(L"A"), L"র্"},
  };
  if (isTraditional) {
    rules.emplace_back(std::wregex(L"c([ক-হড়ঢ়য়])f"), L"$1ো");
    rules.emplace_back(std::wregex(L"c([ক-হড়ঢ়য়])X"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"f"), L"া");
    rules.emplace_back(std::wregex(L"ঁ([া])"), L"$1ঁ");
    rules.emplace_back(std::wregex(L"c([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])"), L"$1ে");
    rules.emplace_back(std::wregex(L"c([ক-হড়ঢ়য়])"), L"$1ে");
    rules.emplace_back(std::wregex(L"C([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"C([ক-হড়ঢ়য়])"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"d([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])"), L"$1ি");
    rules.emplace_back(std::wregex(L"d([ক-হড়ঢ়য়])"), L"$1ি");
  } else {
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])cf"), L"$1ো");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])cf"), L"$1ো");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])cX"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])cX"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"f"), L"া");
    rules.emplace_back(std::wregex(L"ঁ([া])"), L"$1ঁ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])c"), L"$1ে");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])c"), L"$1ে");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])C"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])C"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])d"), L"$1ি");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])d"), L"$1ি");
  }

  rules.emplace_back(std::wregex(L"a"), L"ৃ");
  rules.emplace_back(std::wregex(L"s"), L"ু");
  rules.emplace_back(std::wregex(L"S"), L"ূ");
  rules.emplace_back(std::wregex(L"D"), L"ী");
  rules.emplace_back(std::wregex(L"x"), L"ও");
  rules.emplace_back(std::wregex(L"X"), L"ৗ");

  rules.emplace_back(std::wregex(L"c"), L"ে");
  rules.emplace_back(std::wregex(L"C"), L"ৈ");
  rules.emplace_back(std::wregex(L"d"), L"ি");

  rules.emplace_back(std::wregex(L"([ািীুূৃেৈোৌ])্র"), L"্র$1");
  rules.emplace_back(std::wregex(L"([ািীুূৃেৈোৌ])্য"), L"্য$1");

  return rules;
}

std::vector<Rule> GetProbhatRules(bool isTraditional) {
  std::vector<Rule> rules = {
      {std::wregex(L"\""), L"”"},
      {std::wregex(L"~"), L"“"},
      {std::wregex(L"\\$"), L"৳"},
      {std::wregex(L"&"), L"ঁ"},
      {std::wregex(L"1"), L"১"},
      {std::wregex(L"2"), L"২"},
      {std::wregex(L"3"), L"৩"},
      {std::wregex(L"4"), L"৪"},
      {std::wregex(L"5"), L"৫"},
      {std::wregex(L"6"), L"৬"},
      {std::wregex(L"7"), L"৭"},
      {std::wregex(L"8"), L"৮"},
      {std::wregex(L"9"), L"৯"},
      {std::wregex(L"0"), L"০"},

      {std::wregex(L"/a"), L"আ"},
      {std::wregex(L"/u"), L"উ"},
      {std::wregex(L"/o"), L"ও"},
      {std::wregex(L"/\\}"), L"ঔ"},
      {std::wregex(L"/\\["), L"এ"},
      {std::wregex(L"/\\{"), L"ঐ"},
      {std::wregex(L"/,"), L"ঋ"},
      {std::wregex(L"/w"), L"ঊ"},
      {std::wregex(L"/e"), L"ঈ"},
      {std::wregex(L"/i"), L"ই"},

      {std::wregex(L"Aa"), L"আ"},
      {std::wregex(L"A"), L"অ"},
      {std::wregex(L"q"), L"দ"},
      {std::wregex(L"Q"), L"ধ"},
      {std::wregex(L"w"), L"ূ"},
      {std::wregex(L"W"), L"ঊ"},
      {std::wregex(L"e"), L"ী"},
      {std::wregex(L"E"), L"ঈ"},
      {std::wregex(L"r"), L"র"},
      {std::wregex(L"R"), L"ড়"},
      {std::wregex(L"t"), L"ট"},
      {std::wregex(L"T"), L"ঠ"},
      {std::wregex(L"y"), L"এ"},
      {std::wregex(L"Y"), L"ঐ"},
      {std::wregex(L"u"), L"ু"},
      {std::wregex(L"U"), L"উ"},

      {std::wregex(L"I"), L"ই"},
      {std::wregex(L"o"), L"ও"},
      {std::wregex(L"O"), L"ঔ"},
      {std::wregex(L"p"), L"প"},
      {std::wregex(L"P"), L"ফ"},
      {std::wregex(L"h"), L"হ"},
      {std::wregex(L"H"), L"ঃ"},
      {std::wregex(L"j"), L"জ"},
      {std::wregex(L"J"), L"ঝ"},
      {std::wregex(L"k"), L"ক"},
      {std::wregex(L"K"), L"খ"},
      {std::wregex(L"l"), L"ল"},
      {std::wregex(L"L"), L"ং"},
      {std::wregex(L"v"), L"আ"},
      {std::wregex(L"V"), L"ঋ"},
      {std::wregex(L"b"), L"ব"},
      {std::wregex(L"B"), L"ভ"},
      {std::wregex(L"n"), L"ন"},
      {std::wregex(L"N"), L"ণ"},
      {std::wregex(L"m"), L"ম"},
      {std::wregex(L"M"), L"ঙ"},

      {std::wregex(L"z"), L"য়"},
      {std::wregex(L"Z"), L"য"},
      {std::wregex(L"G"), L"ঘ"},
      {std::wregex(L"g"), L"গ"},
      {std::wregex(L"/"), L"্"},
      {std::wregex(L"([i\\[\\{][ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\|"), L"র্$1"},
      {std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\|"), L"র্$1"},
      {std::wregex(L"([ক-হড়ঢ়য়])\\|"), L"র্$1"},
      {std::wregex(L"\\|"), L"র্"},
      {std::wregex(L"A"), L"অ"},
      {std::wregex(L"f"), L"ত"},
  };
  if (isTraditional) {

    rules.emplace_back(std::wregex(L"\\[([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])a"), L"$1ো");
    rules.emplace_back(std::wregex(L"\\[([ক-হড়ঢ়য়])a"), L"$1ো");
    rules.emplace_back(std::wregex(L"\\[([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\}"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"\\[([ক-হড়ঢ়য়])\\}"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"\\[([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])"), L"$1ে");
    rules.emplace_back(std::wregex(L"\\[([ক-হড়ঢ়য়])"), L"$1ে");
    rules.emplace_back(std::wregex(L"\\{([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"\\{([ক-হড়ঢ়য়])"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"i([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])"), L"$1ি");
    rules.emplace_back(std::wregex(L"i([ক-হড়ঢ়য়])"), L"$1ি");
  } else {

    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\[a"), L"$1ো");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])\\[a"), L"$1ো");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\[\\}"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])\\[\\}"), L"$1ৌ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\["), L"$1ে");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])\\["), L"$1ে");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])\\{"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])\\{"), L"$1ৈ");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])i"), L"$1ি");
    rules.emplace_back(std::wregex(L"([ক-হড়ঢ়য়])i"), L"$1ি");
  }

  rules.emplace_back(std::wregex(L"a"), L"া");
  rules.emplace_back(std::wregex(L"s"), L"স");
  rules.emplace_back(std::wregex(L"S"), L"ষ");
  rules.emplace_back(std::wregex(L"d"), L"ঢ");
  rules.emplace_back(std::wregex(L"D"), L"ী");
  rules.emplace_back(std::wregex(L"x"), L"শ");
  rules.emplace_back(std::wregex(L"X"), L"ঢ়");

  rules.emplace_back(std::wregex(L"\\]"), L"ো");
  rules.emplace_back(std::wregex(L"\\}"), L"ৌ");
  rules.emplace_back(std::wregex(L"c"), L"চ");
  rules.emplace_back(std::wregex(L"C"), L"ছ");
  rules.emplace_back(std::wregex(L"\\["), L"ে");
  rules.emplace_back(std::wregex(L"\\{"), L"ৈ");
  rules.emplace_back(std::wregex(L"i"), L"ি");
  rules.emplace_back(std::wregex(L"([ািীুূৃেৈোৌ])্র"), L"্র$1");
  rules.emplace_back(std::wregex(L"([ািীুূৃেৈোৌ])্য"), L"্য$1");

  return rules;
}

std::wstring ApplyUpstreamRules(std::string_view input, const std::vector<Rule> &rules) {
  std::wstring output(input.begin(), input.end());
  for (const auto &[pattern, replacement] : rules) {
    output = std::regex_replace(output, pattern, replacement);
  }
  return output;
}

std::string WideBengaliToUtf8(const std::wstring &input) {
  std::u32string codepoints;
  codepoints.reserve(input.size());
  for (const wchar_t codepoint : input) {
    // The upstream rule set emits Bengali BMP characters and BMP joiners.
    codepoints.push_back(static_cast<char32_t>(codepoint));
  }
  return suborno::engine::unicode::Utf32ToUtf8(codepoints);
}

// Canonical Unicode allows these Bengali composite vowels in either form:
// U+09CB = U+09C7 U+09BE (ো = ে + া)
// U+09CC = U+09C7 U+09D7 (ৌ = ে + ৗ)
// Keep this comparison-only normalization local to the differential oracle.
std::u32string CanonicalizeBengaliCompositeVowels(std::string_view input) {
  const std::u32string codepoints = suborno::engine::unicode::Utf8ToUtf32(input);
  std::u32string canonical;
  canonical.reserve(codepoints.size() + 2);
  for (const char32_t codepoint : codepoints) {
    if (codepoint == U'\u09CB') {
      canonical.push_back(U'\u09C7');
      canonical.push_back(U'\u09BE');
    } else if (codepoint == U'\u09CC') {
      canonical.push_back(U'\u09C7');
      canonical.push_back(U'\u09D7');
    } else {
      canonical.push_back(codepoint);
    }
  }
  return canonical;
}

void CompareNational(std::string_view input, bool traditional, const std::vector<Rule> &rules) {
  const auto style = traditional ? suborno::engine::TypingStyle::Traditional
                                 : suborno::engine::TypingStyle::Normal;
  const std::string expected = WideBengaliToUtf8(ApplyUpstreamRules(input, rules));
  const std::string actual = suborno::engine::FixedLayouts::ConvertNational(input, style);
  const std::u32string canonicalExpected = CanonicalizeBengaliCompositeVowels(expected);
  const std::u32string canonicalActual = CanonicalizeBengaliCompositeVowels(actual);
  if (canonicalActual != canonicalExpected) {
    std::cerr << "[NATIONAL PARITY]" << '\n';
    std::cerr << "  traditional=" << traditional << '\n';
    std::cerr << "  input='" << input << "'" << '\n';
    std::cerr << "  upstream='" << expected << "'" << '\n';
    std::cerr << "  current='" << actual << "'" << '\n';
    std::cerr << "  upstream_bytes=" << HexBytes(expected) << '\n';
    std::cerr << "  current_bytes=" << HexBytes(actual) << '\n';
  }
  EXPECT_EQ(canonicalActual, canonicalExpected);
}

void CompareProbhat(std::string_view input, bool traditional, const std::vector<Rule> &rules) {
  const auto style = traditional ? suborno::engine::TypingStyle::Traditional
                                 : suborno::engine::TypingStyle::Normal;
  const std::string expected = WideBengaliToUtf8(ApplyUpstreamRules(input, rules));
  const std::string actual = suborno::engine::FixedLayouts::ConvertProbhat(input, style);
  const std::u32string canonicalExpected = CanonicalizeBengaliCompositeVowels(expected);
  const std::u32string canonicalActual = CanonicalizeBengaliCompositeVowels(actual);
  if (canonicalActual != canonicalExpected) {
    std::cerr << "[PROBHAT PARITY]" << '\n';
    std::cerr << "  traditional=" << traditional << '\n';
    std::cerr << "  input='" << input << "'" << '\n';
    std::cerr << "  upstream='" << expected << "'" << '\n';
    std::cerr << "  current='" << actual << "'" << '\n';
    std::cerr << "  upstream_bytes=" << HexBytes(expected) << '\n';
    std::cerr << "  current_bytes=" << HexBytes(actual) << '\n';
  }
  EXPECT_EQ(canonicalActual, canonicalExpected);
}

template <typename Compare> void CompareSingleAndDoubleKeySpace(const Compare &compare) {
  constexpr std::string_view alphabet =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
      "`~!@#$%^&*()-_=+[]{}\\|;:'\",.<>/? ";
  for (const char first : alphabet) {
    compare(std::string(1, first));
    for (const char second : alphabet) {
      std::string pair;
      pair.push_back(first);
      pair.push_back(second);
      compare(pair);
    }
  }
}

} // namespace

SUBORNO_TEST(FixedLayouts, RephWithoutConsonantClusterPreservesUpstreamOrder) {
  EXPECT_EQ(
      suborno::engine::FixedLayouts::ConvertNational("aA", suborno::engine::TypingStyle::Normal),
      "ৃর্");
  EXPECT_EQ(
      suborno::engine::FixedLayouts::ConvertProbhat("a|", suborno::engine::TypingStyle::Normal),
      "ার্");
}

SUBORNO_TEST(FixedLayouts, CompositeKarAndProbhatRephMatchUpstreamOrder) {
  EXPECT_EQ(
      suborno::engine::FixedLayouts::ConvertNational("cf", suborno::engine::TypingStyle::Normal),
      "ো");
  EXPECT_EQ(
      suborno::engine::FixedLayouts::ConvertNational("kcf", suborno::engine::TypingStyle::Normal),
      "তো");
  EXPECT_EQ(
      suborno::engine::FixedLayouts::ConvertProbhat("c|", suborno::engine::TypingStyle::Normal),
      "চর্");
  EXPECT_EQ(
      suborno::engine::FixedLayouts::ConvertProbhat("q|", suborno::engine::TypingStyle::Normal),
      "র্দ");
}

SUBORNO_TEST(FixedLayouts, NationalMatchesPinnedUpstreamRules) {
  for (const bool traditional : {false, true}) {
    const auto rules = GetNationalRules(traditional);
    CompareSingleAndDoubleKeySpace(
        [&](const std::string &input) { CompareNational(input, traditional, rules); });
    constexpr std::array<std::string_view, 16> conjunctCorpus = {
        "ckgvf", "ckgvX", "cjf", "cjX", "dj", "jz", "jdz", "jmA",
        "jzcf",  "hfQVf", "vZ",  "g1",  "g$", "g(", "g9",  "gG",
    };
    for (const auto input : conjunctCorpus) {
      CompareNational(input, traditional, rules);
    }
  }
}

SUBORNO_TEST(FixedLayouts, ProbhatMatchesPinnedUpstreamRules) {
  for (const bool traditional : {false, true}) {
    const auto rules = GetProbhatRules(traditional);
    CompareSingleAndDoubleKeySpace(
        [&](const std::string &input) { CompareProbhat(input, traditional, rules); });
    constexpr std::array<std::string_view, 16> conjunctCorpus = {
        "baLla", "baMla", "ik", "[k",  "k[a", "Aa", "/a",  "/}",
        "/[",    "/{",    "k{", "k[a", "k}a", "k|", "k/r", "k/y",
    };
    for (const auto input : conjunctCorpus) {
      CompareProbhat(input, traditional, rules);
    }
  }
}
