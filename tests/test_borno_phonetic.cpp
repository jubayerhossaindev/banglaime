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

SUBORNO_TEST(BornoPhonetic, OriginalUpstreamConjunctMappings) {
  BornoPhonetic bp;
  EXPECT_EQ(bp.Convert("gg"), "জ্ঞ");
  EXPECT_EQ(bp.Convert("GG"), "জ্ঞ");
  EXPECT_EQ(bp.Convert("Gg"), "জ্ঞ");
  EXPECT_EQ(bp.Convert("gG"), "জ্ঞ");
  EXPECT_EQ(bp.Convert("nch"), "ঞ্ছ");
  EXPECT_EQ(bp.Convert("njh"), "ঞ্ঝ");
  EXPECT_EQ(bp.Convert("ndh"), "ন্ধ");
  EXPECT_EQ(bp.Convert("nTh"), "ন্ঠ");
  EXPECT_EQ(bp.Convert("nth"), "ন্থ");
  EXPECT_EQ(bp.Convert("nj"), "ঞ্জ");
  EXPECT_EQ(bp.Convert("nn"), "ন্ন");
  EXPECT_EQ(bp.Convert("nm"), "ন্ম");
  EXPECT_EQ(bp.Convert("nd"), "ন্দ");
  EXPECT_EQ(bp.Convert("nT"), "ন্ট");
  EXPECT_EQ(bp.Convert("nD"), "ন্ড");
  EXPECT_EQ(bp.Convert("nt"), "ন্ত");
  EXPECT_EQ(bp.Convert("ns"), "ন্স");
  EXPECT_EQ(bp.Convert("nc"), "ঞ্চ");
  EXPECT_EQ(bp.Convert("NgkSh"), "ঙ্ক্ষ");
  EXPECT_EQ(bp.Convert("Ngkkh"), "ঙ্ক্ষ");
  EXPECT_EQ(bp.Convert("NGch"), "ঞ্ছ");
  EXPECT_EQ(bp.Convert("Nggh"), "ঙ্ঘ");
  EXPECT_EQ(bp.Convert("Ngkh"), "ঙ্খ");
  EXPECT_EQ(bp.Convert("NGjh"), "ঞ্ঝ");
  EXPECT_EQ(bp.Convert("ngOI"), "ঙ্গৈ");
  EXPECT_EQ(bp.Convert("ngOU"), "ঙ্গৌ");
  EXPECT_EQ(bp.Convert("Ngkx"), "ঙ্ক্ষ");
  EXPECT_EQ(bp.Convert("NGc"), "ঞ্চ");
  EXPECT_EQ(bp.Convert("ngh"), "ঙ্ঘ");
  EXPECT_EQ(bp.Convert("ngH"), "ংহ");
  EXPECT_EQ(bp.Convert("Ngk"), "ঙ্ক");
  EXPECT_EQ(bp.Convert("Ngx"), "ঙ্ক্ষ");
  EXPECT_EQ(bp.Convert("Ngg"), "ঙ্গ");
  EXPECT_EQ(bp.Convert("Ngm"), "ঙ্ম");
  EXPECT_EQ(bp.Convert("NGj"), "ঞ্জ");
  EXPECT_EQ(bp.Convert("NTh"), "ণ্ঠ");
  EXPECT_EQ(bp.Convert("nkh"), "ঙ্খ");
  EXPECT_EQ(bp.Convert("ngo"), "ঙ্গ");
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
