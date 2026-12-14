// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/BornoPhonetic.h"
#include "../src/engine/Dictionary.h"

using suborno::engine::AutoCorrectDictionary;
using suborno::engine::BornoPhonetic;

SUBORNO_TEST(BornoPhonetic, BasicVowelsConsonantsAndWords) {
  BornoPhonetic bp;
  EXPECT_EQ(bp.Convert("ami"), "আমি");
  EXPECT_EQ(bp.Convert("bangla"), "বাংলা");
  EXPECT_EQ(bp.Convert("suborrNo"), "সুবর্ণ");
  EXPECT_EQ(bp.Convert("desh"), "দেশ");
  EXPECT_EQ(bp.Convert("dEsh"), "দেশ");
  EXPECT_EQ(bp.Convert("Desh"), "ডেশ");
}

SUBORNO_TEST(BornoPhonetic, ConjunctsRephRakarPhala) {
  BornoPhonetic bp;
  EXPECT_EQ(bp.Convert("kkh"), "ক্ষ");
  EXPECT_EQ(bp.Convert("jNG"), "জ্ঞ");
  EXPECT_EQ(bp.Convert("krri"), "কৃ");
  EXPECT_EQ(bp.Convert("rri"), "ঋ");
  EXPECT_EQ(bp.Convert("korrmo"), "কর্ম");
  EXPECT_EQ(bp.Convert("shottO"), "শত্তো");
  EXPECT_EQ(bp.Convert("biSwO"), "বিশ্বো");
}

SUBORNO_TEST(BornoPhonetic, ConsecutiveKarNormalizationAndEscapes) {
  BornoPhonetic bp;
  // Consecutive vowel signs after consonant: k + a + i -> কাই
  EXPECT_EQ(bp.Convert("kai"), "কাই");
  EXPECT_EQ(bp.Convert("bhai"), "ভাই");

  // Backslash escape rules
  EXPECT_EQ(bp.Convert("ami\\"), "আমি\\");
  EXPECT_EQ(bp.Convert("english\\\\"), "english");
  EXPECT_EQ(bp.Convert("a\\\\ami"), "aআমি");
}

SUBORNO_TEST(BornoPhonetic, AutoCorrectIntegration) {
  AutoCorrectDictionary dict;
  EXPECT_TRUE(dict.LoadFromFile(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(dict.Size() > 500);

  BornoPhonetic bp;
  EXPECT_EQ(bp.Convert(":)", &dict, true), ":)");
  EXPECT_EQ(bp.Convert("xD", &dict, true), "xD");
  EXPECT_EQ(bp.Convert("wifi", &dict, true), "ওয়াইফাই");
  EXPECT_EQ(bp.Convert("wifi", &dict, false), "ওইফি");
}

SUBORNO_TEST(BornoPhonetic, InvalidJsonDictionaryDoesNotReplaceLoadedData) {
  AutoCorrectDictionary dict;
  dict.SetEntry("wifi", "waifai");
  EXPECT_FALSE(dict.LoadFromJsonString(R"({"bad":"\uD800"})"));
  EXPECT_FALSE(dict.LoadFromJsonString("{\"bad\":\"line\nbreak\"}"));
  EXPECT_FALSE(dict.LoadFromJsonString("{\"bad\":\"value\",}"));
  EXPECT_FALSE(dict.LoadFromJsonString("{\"one\":\"value\"\"two\":\"value\"}"));
  EXPECT_EQ(dict.Size(), 1u);

  std::string output;
  EXPECT_TRUE(dict.Lookup("wifi", output));
  EXPECT_EQ(output, "waifai");
}
