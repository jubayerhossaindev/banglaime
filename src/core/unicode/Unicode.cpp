// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Unicode.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace suborno::engine::unicode {

namespace {

void AppendUtf8(std::string &out, char32_t cp) {
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    cp = 0xFFFD;
  }
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0U | ((cp >> 6U) & 0x1FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0U | ((cp >> 12U) & 0x0FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else {
    out.push_back(static_cast<char>(0xF0U | ((cp >> 18U) & 0x07U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  }
}

} // namespace

std::u32string Utf8ToUtf32(std::string_view utf8) {
  std::u32string out;
  out.reserve(utf8.size());
  size_t i = 0;
  const size_t n = utf8.size();
  while (i < n) {
    const auto b0 = static_cast<unsigned char>(utf8[i]);
    if (b0 < 0x80) {
      out.push_back(static_cast<char32_t>(b0));
      ++i;
    } else if ((b0 & 0xE0U) == 0xC0U && i + 1 < n) {
      const auto b1 = static_cast<unsigned char>(utf8[i + 1]);
      if ((b1 & 0xC0U) == 0x80U) {
        const char32_t cp = ((b0 & 0x1FU) << 6U) | (b1 & 0x3FU);
        out.push_back(cp >= 0x80 ? cp : 0xFFFD);
        i += 2;
      } else {
        out.push_back(0xFFFD);
        ++i;
      }
    } else if ((b0 & 0xF0U) == 0xE0U && i + 2 < n) {
      const auto b1 = static_cast<unsigned char>(utf8[i + 1]);
      const auto b2 = static_cast<unsigned char>(utf8[i + 2]);
      if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
        char32_t cp = ((b0 & 0x0FU) << 12U) | ((b1 & 0x3FU) << 6U) | (b2 & 0x3FU);
        if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) {
          cp = 0xFFFD;
        }
        out.push_back(cp);
        i += 3;
      } else {
        out.push_back(0xFFFD);
        ++i;
      }
    } else if ((b0 & 0xF8U) == 0xF0U && i + 3 < n) {
      const auto b1 = static_cast<unsigned char>(utf8[i + 1]);
      const auto b2 = static_cast<unsigned char>(utf8[i + 2]);
      const auto b3 = static_cast<unsigned char>(utf8[i + 3]);
      if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
        char32_t cp =
            ((b0 & 0x07U) << 18U) | ((b1 & 0x3FU) << 12U) | ((b2 & 0x3FU) << 6U) | (b3 & 0x3FU);
        if (cp < 0x10000 || cp > 0x10FFFF) {
          cp = 0xFFFD;
        }
        out.push_back(cp);
        i += 4;
      } else {
        out.push_back(0xFFFD);
        ++i;
      }
    } else {
      out.push_back(0xFFFD);
      ++i;
    }
  }
  return out;
}

std::string Utf32ToUtf8(std::u32string_view utf32) {
  std::string out;
  out.reserve(utf32.size() * 3);
  for (const char32_t cp : utf32) {
    AppendUtf8(out, cp);
  }
  return out;
}

std::u16string Utf8ToUtf16(std::string_view utf8) {
  const std::u32string u32 = Utf8ToUtf32(utf8);
  std::u16string out;
  out.reserve(u32.size());
  for (const char32_t cp : u32) {
    if (cp <= 0xFFFF) {
      if (cp >= 0xD800 && cp <= 0xDFFF) {
        out.push_back(0xFFFD);
      } else {
        out.push_back(static_cast<char16_t>(cp));
      }
    } else if (cp <= 0x10FFFF) {
      const char32_t v = cp - 0x10000;
      out.push_back(static_cast<char16_t>(0xD800 + (v >> 10U)));
      out.push_back(static_cast<char16_t>(0xDC00 + (v & 0x3FFU)));
    } else {
      out.push_back(0xFFFD);
    }
  }
  return out;
}

std::string Utf16ToUtf8(std::u16string_view utf16) {
  std::string out;
  out.reserve(utf16.size() * 3);
  for (size_t i = 0; i < utf16.size(); ++i) {
    char32_t cp = utf16[i];
    if (cp >= 0xD800 && cp <= 0xDBFF) {
      if (i + 1 < utf16.size()) {
        const char32_t low = utf16[i + 1];
        if (low >= 0xDC00 && low <= 0xDFFF) {
          cp = 0x10000 + (((cp - 0xD800) << 10U) | (low - 0xDC00));
          ++i;
        } else {
          cp = 0xFFFD;
        }
      } else {
        cp = 0xFFFD;
      }
    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
      cp = 0xFFFD;
    }
    AppendUtf8(out, cp);
  }
  return out;
}

std::string NormalizeConsecutiveKarsUtf8(std::string_view utf8) {
  std::u32string u32 = Utf8ToUtf32(utf8);
  if (u32.size() < 2) {
    return std::string(utf8);
  }
  for (size_t i = 1; i < u32.size(); ++i) {
    if (IsBengaliKarSign(u32[i - 1]) && IsBengaliKarSign(u32[i])) {
      u32[i] = KarSignToIndependentVowel(u32[i]);
    }
  }
  return Utf32ToUtf8(u32);
}

std::string NormalizeNuktaFormsUtf8(std::string_view utf8) {
  // Fast path: U+09DC/U+09DD/U+09DF encode as E0 A7 9C / E0 A7 9D / E0 A7 9F.
  bool needsWork = false;
  for (size_t i = 0; i + 2 < utf8.size(); ++i) {
    if (static_cast<unsigned char>(utf8[i]) == 0xE0 &&
        static_cast<unsigned char>(utf8[i + 1]) == 0xA7) {
      const auto b2 = static_cast<unsigned char>(utf8[i + 2]);
      if (b2 == 0x9C || b2 == 0x9D || b2 == 0x9F) {
        needsWork = true;
        break;
      }
    }
  }
  if (!needsWork) {
    return std::string(utf8);
  }
  std::u32string out;
  out.reserve(utf8.size());
  for (const char32_t cp : Utf8ToUtf32(utf8)) {
    switch (cp) {
    case 0x09DC: // ড় -> ড + ়
      out.push_back(0x09A1);
      out.push_back(kBengaliNukta);
      break;
    case 0x09DD: // ঢ় -> ঢ + ়
      out.push_back(0x09A2);
      out.push_back(kBengaliNukta);
      break;
    case 0x09DF: // য় -> য + ়
      out.push_back(kBengaliYa);
      out.push_back(kBengaliNukta);
      break;
    default:
      out.push_back(cp);
      break;
    }
  }
  return Utf32ToUtf8(out);
}

std::vector<std::string> SplitGraphemeClustersUtf8(std::string_view utf8) {
  const std::u32string u32 = Utf8ToUtf32(utf8);
  std::vector<std::string> clusters;
  size_t i = 0;
  const size_t n = u32.size();
  while (i < n) {
    const size_t start = i;
    const char32_t base = u32[i++];
    if (IsBengaliConsonant(base)) {
      // Absorb (ZWJ/ZWNJ)? Hasanta (ZWJ/ZWNJ)? Consonant chains (conjuncts)
      while (i < n) {
        if (u32[i] == kBengaliNukta) {
          ++i;
          continue;
        }
        if (u32[i] == kBengaliHasanta) {
          ++i;
          if (i < n && (u32[i] == kZWJ || u32[i] == kZWNJ)) {
            ++i;
          }
          if (i < n && IsBengaliConsonant(u32[i])) {
            ++i;
            continue;
          }
          // Trailing explicit hasanta ends conjunct chain
          break;
        }
        if ((u32[i] == kZWJ || u32[i] == kZWNJ) && i + 1 < n && u32[i + 1] == kBengaliHasanta) {
          ++i;
          continue;
        }
        break;
      }
      // Absorb attached vowel sign(s) and post-base Bengali marks
      while (i < n && IsBengaliPostMark(u32[i])) {
        ++i;
      }
    } else if (IsBengaliIndependentVowel(base)) {
      while (i < n && (u32[i] == kBengaliCandrabindu || u32[i] == kBengaliAnusvara ||
                       u32[i] == kBengaliVisarga || u32[i] == kBengaliNukta)) {
        ++i;
      }
    } else {
      while (i < n && (u32[i] == kZWJ || u32[i] == kZWNJ || IsBengaliPostMark(u32[i]))) {
        ++i;
      }
    }
    clusters.push_back(Utf32ToUtf8(std::u32string_view(u32).substr(start, i - start)));
  }
  return clusters;
}

size_t CountGraphemeClustersUtf8(std::string_view utf8) {
  return SplitGraphemeClustersUtf8(utf8).size();
}

bool PopLastGraphemeClusterUtf8(std::string &utf8) {
  if (utf8.empty()) {
    return false;
  }
  auto clusters = SplitGraphemeClustersUtf8(utf8);
  if (clusters.empty()) {
    utf8.clear();
    return false;
  }
  const size_t removeBytes = clusters.back().size();
  utf8.resize(utf8.size() - removeBytes);
  return true;
}

bool PopLastCodePointUtf8(std::string &utf8) {
  if (utf8.empty()) {
    return false;
  }
  size_t i = utf8.size() - 1;
  while (i > 0 && (static_cast<unsigned char>(utf8[i]) & 0xC0U) == 0x80U) {
    --i;
  }
  utf8.resize(i);
  return true;
}

} // namespace suborno::engine::unicode
