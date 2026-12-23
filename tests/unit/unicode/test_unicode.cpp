// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "Unicode.h"
#include "test_framework.h"

#include <cstddef>
#include <string>

namespace u = suborno::engine::unicode;

SUBORNO_TEST(Unicode, UtfRoundtripsAndSurrogates) {
  const std::string bangla = "বাংলা আমার মাতৃভাষা। 😀";
  const std::u32string u32 = u::Utf8ToUtf32(bangla);
  EXPECT_EQ(u::Utf32ToUtf8(u32), bangla);

  const std::u16string u16 = u::Utf8ToUtf16(bangla);
  EXPECT_EQ(u::Utf16ToUtf8(u16), bangla);
}

SUBORNO_TEST(Unicode, BengaliClassifiers) {
  EXPECT_TRUE(u::IsBengaliConsonant(U'ক'));
  EXPECT_TRUE(u::IsBengaliConsonant(U'ড়'));
  EXPECT_TRUE(u::IsBengaliConsonant(U'য়'));
  EXPECT_FALSE(u::IsBengaliConsonant(U'অ'));

  EXPECT_TRUE(u::IsBengaliIndependentVowel(U'আ'));
  EXPECT_TRUE(u::IsBengaliKarSign(U'া'));
  EXPECT_TRUE(u::IsBengaliKarSign(U'ো'));
  EXPECT_EQ(u::KarSignToIndependentVowel(U'ি'), U'ই');
}

SUBORNO_TEST(Unicode, NormalizeConsecutiveKarsBugFix) {
  // Upstream BornoPhonetic passed UTF-8 char bytes to wchar_t classifier, failing to normalize.
  // Verify UTF-32 code point normalization converts consecutive kars properly:
  const std::string input = "কাি"; // ক + া + ি
  EXPECT_EQ(u::NormalizeConsecutiveKarsUtf8(input), "কাই");
  EXPECT_EQ(u::NormalizeConsecutiveKarsUtf8("কিু"), "কিউ");
}

SUBORNO_TEST(Unicode, NormalizeNuktaFormsToNfc) {
  // U+09DF/U+09DC/U+09DD are Full_Composition_Exclusions: NFC decomposes them.
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8("\u09DF"), "\u09AF\u09BC"); // য় -> য + ়
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8("\u09DC"), "\u09A1\u09BC"); // ড় -> ড + ়
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8("\u09DD"), "\u09A2\u09BC"); // ঢ় -> ঢ + ়
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8("তোমা\u09DF"), "তোমা\u09AF\u09BC");
  // Already-NFC and unrelated text pass through unchanged; idempotent.
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8("তোমা\u09AF\u09BC"), "তোমা\u09AF\u09BC");
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8("বাংলা"), "বাংলা");
  EXPECT_EQ(u::NormalizeNuktaFormsUtf8(""), "");
}

SUBORNO_TEST(Unicode, GraphemeClustersAndConjuncts) {
  // "ক্ষমা" = [ক্ষ] [মা] -> 2 grapheme clusters despite 5 code points
  const std::string word = "ক্ষমা";
  EXPECT_EQ(u::CountGraphemeClustersUtf8(word), std::size_t{2});

  std::string editable = word;
  EXPECT_TRUE(u::PopLastGraphemeClusterUtf8(editable));
  EXPECT_EQ(editable, "ক্ষ");
  EXPECT_TRUE(u::PopLastGraphemeClusterUtf8(editable));
  EXPECT_EQ(editable, "");

  // "র‍্যাব" (র + ZWJ + ্ + য + া + ব) -> 2 clusters: [র‍্যা] [ব]
  const std::string ryab = "র\u200D্যাব";
  EXPECT_EQ(u::CountGraphemeClustersUtf8(ryab), std::size_t{2});
}
