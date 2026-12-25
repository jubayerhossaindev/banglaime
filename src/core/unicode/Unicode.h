// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_SRC_CORE_UNICODE_UNICODE_H
#define SUBORNO_SRC_CORE_UNICODE_UNICODE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace suborno::engine::unicode {

// UTF conversion utilities (platform-independent, handles surrogates & invalid bytes safely)
std::u32string Utf8ToUtf32(std::string_view utf8);
std::string Utf32ToUtf8(std::u32string_view utf32);
std::u16string Utf8ToUtf16(std::string_view utf8);
std::string Utf16ToUtf8(std::u16string_view utf16);

// Bengali Unicode block classification (U+0980..U+09FF)
constexpr char32_t kBengaliHasanta = U'\u09CD';
constexpr char32_t kBengaliNukta = U'\u09BC';
constexpr char32_t kBengaliCandrabindu = U'\u0981';
constexpr char32_t kBengaliAnusvara = U'\u0982';
constexpr char32_t kBengaliVisarga = U'\u0983';
constexpr char32_t kBengaliRa = U'\u09B0';
constexpr char32_t kBengaliYa = U'\u09AF';
constexpr char32_t kBengaliKhandaTa = U'\u09CE';
constexpr char32_t kZWNJ = U'\u200C';
constexpr char32_t kZWJ = U'\u200D';

constexpr bool IsBengaliConsonant(char32_t cp) noexcept {
  return (cp >= 0x0995 && cp <= 0x09B9) || cp == 0x09DC || cp == 0x09DD || cp == 0x09DF;
}

constexpr bool IsBengaliIndependentVowel(char32_t cp) noexcept {
  return cp >= 0x0985 && cp <= 0x0994;
}

constexpr bool IsBengaliKarSign(char32_t cp) noexcept {
  return (cp >= 0x09BE && cp <= 0x09C4) || (cp >= 0x09C7 && cp <= 0x09C8) ||
         (cp >= 0x09CB && cp <= 0x09CC) || cp == 0x09D7;
}

constexpr bool IsBengaliPostMark(char32_t cp) noexcept {
  return IsBengaliKarSign(cp) || cp == kBengaliCandrabindu || cp == kBengaliAnusvara ||
         cp == kBengaliVisarga || cp == kBengaliNukta;
}

constexpr char32_t KarSignToIndependentVowel(char32_t sign) noexcept {
  switch (sign) {
  case 0x09BE:
    return 0x0986; // া -> আ
  case 0x09BF:
    return 0x0987; // ি -> ই
  case 0x09C0:
    return 0x0988; // ী -> ঈ
  case 0x09C1:
    return 0x0989; // ু -> উ
  case 0x09C2:
    return 0x098A; // ূ -> ঊ
  case 0x09C3:
    return 0x098B; // ৃ -> ঋ
  case 0x09C7:
    return 0x098F; // ে -> এ
  case 0x09C8:
    return 0x0990; // ৈ -> ঐ
  case 0x09CB:
    return 0x0993; // ো -> ও
  case 0x09CC:     // ৌ -> ঔ
  case 0x09D7:     // ৗ -> ঔ
    return 0x0994;
  default:
    return sign;
  }
}

// Fixes BornoPhonetic UTF-8 bug: operates on Unicode code points, converting any
// second consecutive kar sign into its corresponding independent vowel.
std::string NormalizeConsecutiveKarsUtf8(std::string_view utf8);

// NFC form for the three Bengali nukta letters. U+09DC (ড়), U+09DD (ঢ়) and
// U+09DF (য়) are Unicode Full_Composition_Exclusions: NFC always decomposes
// them to base + U+09BC (ড় = ড + ়, ঢ় = ঢ + ়, য় = য + ়). Hosts such as
// Windows Notepad already normalize committed text to NFC, so emitting the
// precomposed forms made the same typed word land as different code points in
// different applications. Product output therefore uses the NFC sequence.
std::string NormalizeNuktaFormsUtf8(std::string_view utf8);

// Grapheme cluster segmentation for Bengali (handles conjuncts C(্C)*, ZWJ/ZWNJ, kars, marks)
std::vector<std::string> SplitGraphemeClustersUtf8(std::string_view utf8);
size_t CountGraphemeClustersUtf8(std::string_view utf8);
bool PopLastGraphemeClusterUtf8(std::string &utf8);
bool PopLastCodePointUtf8(std::string &utf8);

} // namespace suborno::engine::unicode

#endif // SUBORNO_SRC_CORE_UNICODE_UNICODE_H
