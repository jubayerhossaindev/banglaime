// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "AvroPhonetic.h"
#include "Dictionary.h"
#include "test_framework.h"

using suborno::engine::AutoCorrectDictionary;
using suborno::engine::AvroPhonetic;

SUBORNO_TEST(AvroPhonetic, StandardTransliteration) {
  EXPECT_EQ(AvroPhonetic::Convert("ami"), "আমি");
  EXPECT_EQ(AvroPhonetic::Convert("bangla"), "বাংলা");
  EXPECT_EQ(AvroPhonetic::Convert("amar sOnar bangla"), "আমার সোনার বাংলা");
  EXPECT_EQ(AvroPhonetic::Convert("O"), "ও");
  EXPECT_EQ(AvroPhonetic::Convert("kotha"), "কথা");
  EXPECT_EQ(AvroPhonetic::Convert("brriShTi"), "বৃষ্টি");
  EXPECT_EQ(AvroPhonetic::Convert("kShoma"), "ক্ষমা");
}

SUBORNO_TEST(AvroPhonetic, NumbersAndDecimalEightFix) {
  EXPECT_EQ(AvroPhonetic::Convert("0123456789"), "০১২৩৪৫৬৭৮৯");
  // Verifies upstream Number() bug fix where '8' was missing before decimal '.'
  EXPECT_EQ(AvroPhonetic::Convert("0.8"), "০.৮");
  EXPECT_EQ(AvroPhonetic::Convert("3.14"), "৩.১৪");
}

SUBORNO_TEST(AvroPhonetic, AutoCorrectAndEnglishPassthrough) {
  AutoCorrectDictionary dict;
  EXPECT_TRUE(dict.LoadFromFile(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));

  EXPECT_EQ(AvroPhonetic::Convert(":)", &dict, true), ":)");
  EXPECT_EQ(AvroPhonetic::Convert("wikipedia", &dict, true), "উইকিপিডিয়া");
  EXPECT_EQ(AvroPhonetic::Convert("100.", &dict, true), "১০০।");
}
