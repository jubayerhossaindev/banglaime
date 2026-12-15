// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "BornoPhonetic.h"
#include "Dictionary.h"

#include <string>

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


SUBORNO_TEST(BornoPhonetic, CompleteOriginalUpstreamConjunctTable) {
  // Exact 193 key/output pairs from JayedAhsan/BornoTSF at
  // 2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5.
  BornoPhonetic bp;
  EXPECT_EQ(bp.Convert("kkhN"), "ক্ষ্ণ");
  EXPECT_EQ(bp.Convert("kShN"), "ক্ষ্ণ");
  EXPECT_EQ(bp.Convert("kkhm"), "ক্ষ্ম");
  EXPECT_EQ(bp.Convert("kShm"), "ক্ষ্ম");
  EXPECT_EQ(bp.Convert("kxN"), "ক্ষ্ণ");
  EXPECT_EQ(bp.Convert("kxm"), "ক্ষ্ম");
  EXPECT_EQ(bp.Convert("kkh"), "ক্ষ");
  EXPECT_EQ(bp.Convert("kSh"), "ক্ষ");
  EXPECT_EQ(bp.Convert("ksh"), "ক্শ");
  EXPECT_EQ(bp.Convert("kx"), "ক্ষ");
  EXPECT_EQ(bp.Convert("kk"), "ক্ক");
  EXPECT_EQ(bp.Convert("kT"), "ক্ট");
  EXPECT_EQ(bp.Convert("kt"), "ক্ত");
  EXPECT_EQ(bp.Convert("km"), "ক্ম");
  EXPECT_EQ(bp.Convert("kl"), "ক্ল");
  EXPECT_EQ(bp.Convert("ks"), "ক্স");
  EXPECT_EQ(bp.Convert("ghn"), "ঘ্ন");
  EXPECT_EQ(bp.Convert("Ghn"), "ঘ্ন");
  EXPECT_EQ(bp.Convert("gdh"), "গ্ধ");
  EXPECT_EQ(bp.Convert("Gdh"), "গ্ধ");
  EXPECT_EQ(bp.Convert("gN"), "গ্ণ");
  EXPECT_EQ(bp.Convert("GN"), "গ্ণ");
  EXPECT_EQ(bp.Convert("gn"), "গ্ন");
  EXPECT_EQ(bp.Convert("Gn"), "গ্ন");
  EXPECT_EQ(bp.Convert("gm"), "গ্ম");
  EXPECT_EQ(bp.Convert("Gm"), "গ্ম");
  EXPECT_EQ(bp.Convert("gl"), "গ্ল");
  EXPECT_EQ(bp.Convert("Gl"), "গ্ল");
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
  EXPECT_EQ(bp.Convert("nga"), "ঙ্গা");
  EXPECT_EQ(bp.Convert("ngi"), "ঙ্গি");
  EXPECT_EQ(bp.Convert("ngI"), "ঙ্গী");
  EXPECT_EQ(bp.Convert("ngu"), "ঙ্গু");
  EXPECT_EQ(bp.Convert("ngU"), "ঙ্গূ");
  EXPECT_EQ(bp.Convert("nge"), "ঙ্গে");
  EXPECT_EQ(bp.Convert("ngO"), "ঙ্গো");
  EXPECT_EQ(bp.Convert("NDh"), "ণ্ঢ");
  EXPECT_EQ(bp.Convert("nsh"), "নশ");
  EXPECT_EQ(bp.Convert("Ngr"), "ঙ্র");
  EXPECT_EQ(bp.Convert("NGr"), "ঞ্র");
  EXPECT_EQ(bp.Convert("Ng"), "ঙ");
  EXPECT_EQ(bp.Convert("NG"), "ঞ");
  EXPECT_EQ(bp.Convert("nk"), "ঙ্ক");
  EXPECT_EQ(bp.Convert("NN"), "ণ্ণ");
  EXPECT_EQ(bp.Convert("Nn"), "ণ্ণ");
  EXPECT_EQ(bp.Convert("Nm"), "ণ্ম");
  EXPECT_EQ(bp.Convert("NT"), "ণ্ট");
  EXPECT_EQ(bp.Convert("ND"), "ণ্ড");
  EXPECT_EQ(bp.Convert("cNG"), "চ্ঞ");
  EXPECT_EQ(bp.Convert("cch"), "চ্ছ");
  EXPECT_EQ(bp.Convert("cc"), "চ্চ");
  EXPECT_EQ(bp.Convert("jjh"), "জ্ঝ");
  EXPECT_EQ(bp.Convert("jNG"), "জ্ঞ");
  EXPECT_EQ(bp.Convert("jj"), "জ্জ");
  EXPECT_EQ(bp.Convert("tth"), "ত্থ");
  EXPECT_EQ(bp.Convert("tn"), "ত্ন");
  EXPECT_EQ(bp.Convert("tm"), "ত্ম");
  EXPECT_EQ(bp.Convert("tt"), "ত্ত");
  EXPECT_EQ(bp.Convert("TT"), "ট্ট");
  EXPECT_EQ(bp.Convert("Tm"), "ট্ম");
  EXPECT_EQ(bp.Convert("dhn"), "ধ্ন");
  EXPECT_EQ(bp.Convert("dhm"), "ধ্ম");
  EXPECT_EQ(bp.Convert("dgh"), "দ্ঘ");
  EXPECT_EQ(bp.Convert("ddh"), "দ্ধ");
  EXPECT_EQ(bp.Convert("dbh"), "দ্ভ");
  EXPECT_EQ(bp.Convert("dv"), "দ্ভ");
  EXPECT_EQ(bp.Convert("dm"), "দ্ম");
  EXPECT_EQ(bp.Convert("dg"), "দ্গ");
  EXPECT_EQ(bp.Convert("dd"), "দ্দ");
  EXPECT_EQ(bp.Convert("DD"), "ড্ড");
  EXPECT_EQ(bp.Convert("phl"), "ফ্ল");
  EXPECT_EQ(bp.Convert("pT"), "প্ট");
  EXPECT_EQ(bp.Convert("pt"), "প্ত");
  EXPECT_EQ(bp.Convert("pn"), "প্ন");
  EXPECT_EQ(bp.Convert("pp"), "প্প");
  EXPECT_EQ(bp.Convert("pl"), "প্ল");
  EXPECT_EQ(bp.Convert("ps"), "প্স");
  EXPECT_EQ(bp.Convert("fl"), "ফ্ল");
  EXPECT_EQ(bp.Convert("bdh"), "ব্ধ");
  EXPECT_EQ(bp.Convert("bhl"), "ভ্ল");
  EXPECT_EQ(bp.Convert("bj"), "ব্জ");
  EXPECT_EQ(bp.Convert("bd"), "ব্দ");
  EXPECT_EQ(bp.Convert("bb"), "ব্ব");
  EXPECT_EQ(bp.Convert("bl"), "ব্ল");
  EXPECT_EQ(bp.Convert("vl"), "ভ্ল");
  EXPECT_EQ(bp.Convert("mth"), "ম্থ");
  EXPECT_EQ(bp.Convert("mph"), "ম্ফ");
  EXPECT_EQ(bp.Convert("mbh"), "ম্ভ");
  EXPECT_EQ(bp.Convert("mpl"), "মপ্ল");
  EXPECT_EQ(bp.Convert("mn"), "ম্ন");
  EXPECT_EQ(bp.Convert("mp"), "ম্প");
  EXPECT_EQ(bp.Convert("mv"), "ম্ভ");
  EXPECT_EQ(bp.Convert("mm"), "ম্ম");
  EXPECT_EQ(bp.Convert("ml"), "ম্ল");
  EXPECT_EQ(bp.Convert("mb"), "ম্ব");
  EXPECT_EQ(bp.Convert("mf"), "ম্ফ");
  EXPECT_EQ(bp.Convert("Rg"), "ড়্গ");
  EXPECT_EQ(bp.Convert("oZ"), "অ্য");
  EXPECT_EQ(bp.Convert("lbh"), "ল্ভ");
  EXPECT_EQ(bp.Convert("ldh"), "ল্ধ");
  EXPECT_EQ(bp.Convert("lkh"), "ল্খ");
  EXPECT_EQ(bp.Convert("lgh"), "ল্ঘ");
  EXPECT_EQ(bp.Convert("lph"), "ল্ফ");
  EXPECT_EQ(bp.Convert("lk"), "ল্ক");
  EXPECT_EQ(bp.Convert("lg"), "ল্গ");
  EXPECT_EQ(bp.Convert("lT"), "ল্ট");
  EXPECT_EQ(bp.Convert("lD"), "ল্ড");
  EXPECT_EQ(bp.Convert("lp"), "ল্প");
  EXPECT_EQ(bp.Convert("lv"), "ল্ভ");
  EXPECT_EQ(bp.Convert("lm"), "ল্ম");
  EXPECT_EQ(bp.Convert("ll"), "ল্ল");
  EXPECT_EQ(bp.Convert("lb"), "ল্ব");
  EXPECT_EQ(bp.Convert("shch"), "শ্ছ");
  EXPECT_EQ(bp.Convert("Sch"), "শ্ছ");
  EXPECT_EQ(bp.Convert("skl"), "স্ক্ল");
  EXPECT_EQ(bp.Convert("skh"), "স্খ");
  EXPECT_EQ(bp.Convert("sth"), "স্থ");
  EXPECT_EQ(bp.Convert("sph"), "স্ফ");
  EXPECT_EQ(bp.Convert("shc"), "শ্চ");
  EXPECT_EQ(bp.Convert("sht"), "শ্ত");
  EXPECT_EQ(bp.Convert("shn"), "শ্ন");
  EXPECT_EQ(bp.Convert("shm"), "শ্ম");
  EXPECT_EQ(bp.Convert("spl"), "স্প্ল");
  EXPECT_EQ(bp.Convert("shl"), "শ্ল");
  EXPECT_EQ(bp.Convert("sk"), "স্ক");
  EXPECT_EQ(bp.Convert("Sc"), "শ্চ");
  EXPECT_EQ(bp.Convert("sT"), "স্ট");
  EXPECT_EQ(bp.Convert("st"), "স্ত");
  EXPECT_EQ(bp.Convert("sn"), "স্ন");
  EXPECT_EQ(bp.Convert("sp"), "স্প");
  EXPECT_EQ(bp.Convert("sf"), "স্ফ");
  EXPECT_EQ(bp.Convert("sm"), "স্ম");
  EXPECT_EQ(bp.Convert("sl"), "স্ল");
  EXPECT_EQ(bp.Convert("ShTh"), "ষ্ঠ");
  EXPECT_EQ(bp.Convert("Shph"), "ষ্ফ");
  EXPECT_EQ(bp.Convert("Shk"), "ষ্ক");
  EXPECT_EQ(bp.Convert("ShT"), "ষ্ট");
  EXPECT_EQ(bp.Convert("ShN"), "ষ্ণ");
  EXPECT_EQ(bp.Convert("Shp"), "ষ্প");
  EXPECT_EQ(bp.Convert("Shf"), "ষ্ফ");
  EXPECT_EQ(bp.Convert("Shm"), "ষ্ম");
  EXPECT_EQ(bp.Convert("SHTh"), "ষ্ঠ");
  EXPECT_EQ(bp.Convert("SHph"), "ষ্ফ");
  EXPECT_EQ(bp.Convert("SHk"), "ষ্ক");
  EXPECT_EQ(bp.Convert("SHT"), "ষ্ট");
  EXPECT_EQ(bp.Convert("SHN"), "ষ্ণ");
  EXPECT_EQ(bp.Convert("SHp"), "ষ্প");
  EXPECT_EQ(bp.Convert("SHf"), "ষ্ফ");
  EXPECT_EQ(bp.Convert("SHm"), "ষ্ম");
  EXPECT_EQ(bp.Convert("Sn"), "শ্ন");
  EXPECT_EQ(bp.Convert("Sm"), "শ্ম");
  EXPECT_EQ(bp.Convert("Sl"), "শ্ল");
  EXPECT_EQ(bp.Convert("hN"), "হ্ণ");
  EXPECT_EQ(bp.Convert("hn"), "হ্ন");
  EXPECT_EQ(bp.Convert("hm"), "হ্ম");
  EXPECT_EQ(bp.Convert("hl"), "হ্ল");


  BornoPhonetic bp;
  EXPECT_EQ(std::size(kCases), static_cast<size_t>(193));
  for (const auto& [input, expected] : kCases) {
    EXPECT_EQ(bp.Convert(std::string(input)), std::string(expected));
  }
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
