// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/AvroPhonetic.h"
#include "../src/engine/Dictionary.h"

using suborno::engine::AutoCorrectDictionary;
using suborno::engine::AvroPhonetic;

SUBORNO_TEST(AvroPhonetic, StandardTransliteration) {
  AvroPhonetic avro;
  EXPECT_EQ(avro.Convert("ami"), "আমি");
  EXPECT_EQ(avro.Convert("amar"), "আমার");
  EXPECT_EQ(avro.Convert("bangla"), "বাংলা");
  EXPECT_EQ(avro.Convert("amar sOnar bangla"), "আমার সোনার বাংলা");
  EXPECT_EQ(avro.Convert("O"), "ও");
  EXPECT_EQ(avro.Convert("kotha"), "কথা");
  EXPECT_EQ(avro.Convert("brriShTi"), "বৃষ্টি");
  EXPECT_EQ(avro.Convert("kShoma"), "ক্ষমা");
}

SUBORNO_TEST(AvroPhonetic, NumbersAndDecimalEightFix) {
  AvroPhonetic avro;
  EXPECT_EQ(avro.Convert("0123456789"), "০১২৩৪৫৬৭৮৯");
  // Verifies upstream Number() bug fix where '8' was missing before decimal '.'
  EXPECT_EQ(avro.Convert("0.8"), "০.৮");
  EXPECT_EQ(avro.Convert("3.14"), "৩.১৪");
}

SUBORNO_TEST(AvroPhonetic, AutoCorrectAndEnglishPassthrough) {
  AutoCorrectDictionary dict;
  EXPECT_TRUE(dict.LoadFromFile(suborno::test::AssetPath("dictionaries/ac.json")));

  AvroPhonetic avro;
  EXPECT_EQ(avro.Convert(":)", &dict, true), ":)");
  EXPECT_EQ(avro.Convert("wikipedia", &dict, true), "উইকিপেডিয়া");
  EXPECT_EQ(avro.Convert("100.", &dict, true), "১০০।");
}
