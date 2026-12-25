// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "BornoPhonetic.h"
#include "Dictionary.h"
#include "test_framework.h"

#include <string>

using suborno::engine::AutoCorrectDictionary;
using suborno::engine::BornoPhonetic;

SUBORNO_TEST(BornoPhonetic, BasicVowelsConsonantsAndWords) {
  EXPECT_EQ(BornoPhonetic::Convert("ami"), "আমি");
  EXPECT_EQ(BornoPhonetic::Convert("bangla"), "বাংলা");
  EXPECT_EQ(BornoPhonetic::Convert("suborrNo"), "সুবর্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("desh"), "দেশ");
  EXPECT_EQ(BornoPhonetic::Convert("dEsh"), "দেশ");
  EXPECT_EQ(BornoPhonetic::Convert("Desh"), "ডেশ");
}

SUBORNO_TEST(BornoPhonetic, ConjunctsRephRakarPhala) {
  EXPECT_EQ(BornoPhonetic::Convert("kkh"), "ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("jNG"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("krri"), "কৃ");
  EXPECT_EQ(BornoPhonetic::Convert("rri"), "ঋ");
  EXPECT_EQ(BornoPhonetic::Convert("korrmo"), "কর্ম");
  EXPECT_EQ(BornoPhonetic::Convert("shottO"), "শত্তো");
  EXPECT_EQ(BornoPhonetic::Convert("biSwO"), "বিশ্বো");
}

SUBORNO_TEST(BornoPhonetic, ExtendedConjunctMappings) {
  EXPECT_EQ(BornoPhonetic::Convert("gg"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("GG"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("Gg"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("gG"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("nch"), "ঞ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("njh"), "ঞ্ঝ");
  EXPECT_EQ(BornoPhonetic::Convert("ndh"), "ন্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("nTh"), "ন্ঠ");
  EXPECT_EQ(BornoPhonetic::Convert("nth"), "ন্থ");
  EXPECT_EQ(BornoPhonetic::Convert("nj"), "ঞ্জ");
  EXPECT_EQ(BornoPhonetic::Convert("nn"), "ন্ন");
  EXPECT_EQ(BornoPhonetic::Convert("nm"), "ন্ম");
  EXPECT_EQ(BornoPhonetic::Convert("nd"), "ন্দ");
  EXPECT_EQ(BornoPhonetic::Convert("nT"), "ন্ট");
  EXPECT_EQ(BornoPhonetic::Convert("nD"), "ন্ড");
  EXPECT_EQ(BornoPhonetic::Convert("nt"), "ন্ত");
  EXPECT_EQ(BornoPhonetic::Convert("ns"), "ন্স");
  EXPECT_EQ(BornoPhonetic::Convert("nc"), "ঞ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("NgkSh"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngkkh"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("NGch"), "ঞ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("Nggh"), "ঙ্ঘ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngkh"), "ঙ্খ");
  EXPECT_EQ(BornoPhonetic::Convert("NGjh"), "ঞ্ঝ");
  EXPECT_EQ(BornoPhonetic::Convert("ngOI"), "ঙ্গৈ");
  EXPECT_EQ(BornoPhonetic::Convert("ngOU"), "ঙ্গৌ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngkx"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("NGc"), "ঞ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("ngh"), "ঙ্ঘ");
  EXPECT_EQ(BornoPhonetic::Convert("ngH"), "ংহ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngk"), "ঙ্ক");
  EXPECT_EQ(BornoPhonetic::Convert("Ngx"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngg"), "ঙ্গ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngm"), "ঙ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("NGj"), "ঞ্জ");
  EXPECT_EQ(BornoPhonetic::Convert("NTh"), "ণ্ঠ");
  EXPECT_EQ(BornoPhonetic::Convert("nkh"), "ঙ্খ");
  EXPECT_EQ(BornoPhonetic::Convert("ngo"), "ঙ্গ");
}

SUBORNO_TEST(BornoPhonetic, CompleteConjunctTable) {
  // Golden table: 193 key/output pairs pinning every conjunct mapping
  // this layout promises. Any intentional mapping change must update
  // the affected pair here in the same change.
  EXPECT_EQ(BornoPhonetic::Convert("kkhN"), "ক্ষ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("kShN"), "ক্ষ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("kkhm"), "ক্ষ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("kShm"), "ক্ষ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("kxN"), "ক্ষ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("kxm"), "ক্ষ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("kkh"), "ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("kSh"), "ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("ksh"), "ক্শ");
  EXPECT_EQ(BornoPhonetic::Convert("kx"), "ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("kk"), "ক্ক");
  EXPECT_EQ(BornoPhonetic::Convert("kT"), "ক্ট");
  EXPECT_EQ(BornoPhonetic::Convert("kt"), "ক্ত");
  EXPECT_EQ(BornoPhonetic::Convert("km"), "ক্ম");
  EXPECT_EQ(BornoPhonetic::Convert("kl"), "ক্ল");
  EXPECT_EQ(BornoPhonetic::Convert("ks"), "ক্স");
  EXPECT_EQ(BornoPhonetic::Convert("ghn"), "ঘ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("Ghn"), "ঘ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("gdh"), "গ্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("Gdh"), "গ্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("gN"), "গ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("GN"), "গ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("gn"), "গ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("Gn"), "গ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("gm"), "গ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("Gm"), "গ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("gl"), "গ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("Gl"), "গ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("gg"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("GG"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("Gg"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("gG"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("nch"), "ঞ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("njh"), "ঞ্ঝ");
  EXPECT_EQ(BornoPhonetic::Convert("ndh"), "ন্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("nTh"), "ন্ঠ");
  EXPECT_EQ(BornoPhonetic::Convert("nth"), "ন্থ");
  EXPECT_EQ(BornoPhonetic::Convert("nj"), "ঞ্জ");
  EXPECT_EQ(BornoPhonetic::Convert("nn"), "ন্ন");
  EXPECT_EQ(BornoPhonetic::Convert("nm"), "ন্ম");
  EXPECT_EQ(BornoPhonetic::Convert("nd"), "ন্দ");
  EXPECT_EQ(BornoPhonetic::Convert("nT"), "ন্ট");
  EXPECT_EQ(BornoPhonetic::Convert("nD"), "ন্ড");
  EXPECT_EQ(BornoPhonetic::Convert("nt"), "ন্ত");
  EXPECT_EQ(BornoPhonetic::Convert("ns"), "ন্স");
  EXPECT_EQ(BornoPhonetic::Convert("nc"), "ঞ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("NgkSh"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngkkh"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("NGch"), "ঞ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("Nggh"), "ঙ্ঘ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngkh"), "ঙ্খ");
  EXPECT_EQ(BornoPhonetic::Convert("NGjh"), "ঞ্ঝ");
  EXPECT_EQ(BornoPhonetic::Convert("ngOI"), "ঙ্গৈ");
  EXPECT_EQ(BornoPhonetic::Convert("ngOU"), "ঙ্গৌ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngkx"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("NGc"), "ঞ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("ngh"), "ঙ্ঘ");
  EXPECT_EQ(BornoPhonetic::Convert("ngH"), "ংহ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngk"), "ঙ্ক");
  EXPECT_EQ(BornoPhonetic::Convert("Ngx"), "ঙ্ক্ষ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngg"), "ঙ্গ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngm"), "ঙ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("NGj"), "ঞ্জ");
  EXPECT_EQ(BornoPhonetic::Convert("NTh"), "ণ্ঠ");
  EXPECT_EQ(BornoPhonetic::Convert("nkh"), "ঙ্খ");
  EXPECT_EQ(BornoPhonetic::Convert("ngo"), "ঙ্গ");
  EXPECT_EQ(BornoPhonetic::Convert("nga"), "ঙ্গা");
  EXPECT_EQ(BornoPhonetic::Convert("ngi"), "ঙ্গি");
  EXPECT_EQ(BornoPhonetic::Convert("ngI"), "ঙ্গী");
  EXPECT_EQ(BornoPhonetic::Convert("ngu"), "ঙ্গু");
  EXPECT_EQ(BornoPhonetic::Convert("ngU"), "ঙ্গূ");
  EXPECT_EQ(BornoPhonetic::Convert("nge"), "ঙ্গে");
  EXPECT_EQ(BornoPhonetic::Convert("ngO"), "ঙ্গো");
  EXPECT_EQ(BornoPhonetic::Convert("NDh"), "ণ্ঢ");
  EXPECT_EQ(BornoPhonetic::Convert("nsh"), "নশ");
  EXPECT_EQ(BornoPhonetic::Convert("Ngr"), "ঙ্র");
  EXPECT_EQ(BornoPhonetic::Convert("NGr"), "ঞ্র");
  EXPECT_EQ(BornoPhonetic::Convert("Ng"), "ঙ");
  EXPECT_EQ(BornoPhonetic::Convert("NG"), "ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("nk"), "ঙ্ক");
  EXPECT_EQ(BornoPhonetic::Convert("NN"), "ণ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("Nn"), "ণ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("Nm"), "ণ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("NT"), "ণ্ট");
  EXPECT_EQ(BornoPhonetic::Convert("ND"), "ণ্ড");
  EXPECT_EQ(BornoPhonetic::Convert("cNG"), "চ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("cch"), "চ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("cc"), "চ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("jjh"), "জ্ঝ");
  EXPECT_EQ(BornoPhonetic::Convert("jNG"), "জ্ঞ");
  EXPECT_EQ(BornoPhonetic::Convert("jj"), "জ্জ");
  EXPECT_EQ(BornoPhonetic::Convert("tth"), "ত্থ");
  EXPECT_EQ(BornoPhonetic::Convert("tn"), "ত্ন");
  EXPECT_EQ(BornoPhonetic::Convert("tm"), "ত্ম");
  EXPECT_EQ(BornoPhonetic::Convert("tt"), "ত্ত");
  EXPECT_EQ(BornoPhonetic::Convert("TT"), "ট্ট");
  EXPECT_EQ(BornoPhonetic::Convert("Tm"), "ট্ম");
  EXPECT_EQ(BornoPhonetic::Convert("dhn"), "ধ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("dhm"), "ধ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("dgh"), "দ্ঘ");
  EXPECT_EQ(BornoPhonetic::Convert("ddh"), "দ্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("dbh"), "দ্ভ");
  EXPECT_EQ(BornoPhonetic::Convert("dv"), "দ্ভ");
  EXPECT_EQ(BornoPhonetic::Convert("dm"), "দ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("dg"), "দ্গ");
  EXPECT_EQ(BornoPhonetic::Convert("dd"), "দ্দ");
  EXPECT_EQ(BornoPhonetic::Convert("DD"), "ড্ড");
  EXPECT_EQ(BornoPhonetic::Convert("phl"), "ফ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("pT"), "প্ট");
  EXPECT_EQ(BornoPhonetic::Convert("pt"), "প্ত");
  EXPECT_EQ(BornoPhonetic::Convert("pn"), "প্ন");
  EXPECT_EQ(BornoPhonetic::Convert("pp"), "প্প");
  EXPECT_EQ(BornoPhonetic::Convert("pl"), "প্ল");
  EXPECT_EQ(BornoPhonetic::Convert("ps"), "প্স");
  EXPECT_EQ(BornoPhonetic::Convert("fl"), "ফ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("bdh"), "ব্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("bhl"), "ভ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("bj"), "ব্জ");
  EXPECT_EQ(BornoPhonetic::Convert("bd"), "ব্দ");
  EXPECT_EQ(BornoPhonetic::Convert("bb"), "ব্ব");
  EXPECT_EQ(BornoPhonetic::Convert("bl"), "ব্ল");
  EXPECT_EQ(BornoPhonetic::Convert("vl"), "ভ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("mth"), "ম্থ");
  EXPECT_EQ(BornoPhonetic::Convert("mph"), "ম্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("mbh"), "ম্ভ");
  EXPECT_EQ(BornoPhonetic::Convert("mpl"), "মপ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("mn"), "ম্ন");
  EXPECT_EQ(BornoPhonetic::Convert("mp"), "ম্প");
  EXPECT_EQ(BornoPhonetic::Convert("mv"), "ম্ভ");
  EXPECT_EQ(BornoPhonetic::Convert("mm"), "ম্ম");
  EXPECT_EQ(BornoPhonetic::Convert("ml"), "ম্ল");
  EXPECT_EQ(BornoPhonetic::Convert("mb"), "ম্ব");
  EXPECT_EQ(BornoPhonetic::Convert("mf"), "ম্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("Rg"), "ড়্গ");
  EXPECT_EQ(BornoPhonetic::Convert("oZ"), "অ্য");
  EXPECT_EQ(BornoPhonetic::Convert("lbh"), "ল্ভ");
  EXPECT_EQ(BornoPhonetic::Convert("ldh"), "ল্ধ");
  EXPECT_EQ(BornoPhonetic::Convert("lkh"), "ল্খ");
  EXPECT_EQ(BornoPhonetic::Convert("lgh"), "ল্ঘ");
  EXPECT_EQ(BornoPhonetic::Convert("lph"), "ল্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("lk"), "ল্ক");
  EXPECT_EQ(BornoPhonetic::Convert("lg"), "ল্গ");
  EXPECT_EQ(BornoPhonetic::Convert("lT"), "ল্ট");
  EXPECT_EQ(BornoPhonetic::Convert("lD"), "ল্ড");
  EXPECT_EQ(BornoPhonetic::Convert("lp"), "ল্প");
  EXPECT_EQ(BornoPhonetic::Convert("lv"), "ল্ভ");
  EXPECT_EQ(BornoPhonetic::Convert("lm"), "ল্ম");
  EXPECT_EQ(BornoPhonetic::Convert("ll"), "ল্ল");
  EXPECT_EQ(BornoPhonetic::Convert("lb"), "ল্ব");
  EXPECT_EQ(BornoPhonetic::Convert("shch"), "শ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("Sch"), "শ্ছ");
  EXPECT_EQ(BornoPhonetic::Convert("skl"), "স্ক্ল");
  EXPECT_EQ(BornoPhonetic::Convert("skh"), "স্খ");
  EXPECT_EQ(BornoPhonetic::Convert("sth"), "স্থ");
  EXPECT_EQ(BornoPhonetic::Convert("sph"), "স্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("shc"), "শ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("sht"), "শ্ত");
  EXPECT_EQ(BornoPhonetic::Convert("shn"), "শ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("shm"), "শ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("spl"), "স্প্ল");
  EXPECT_EQ(BornoPhonetic::Convert("shl"), "শ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("sk"), "স্ক");
  EXPECT_EQ(BornoPhonetic::Convert("Sc"), "শ্চ");
  EXPECT_EQ(BornoPhonetic::Convert("sT"), "স্ট");
  EXPECT_EQ(BornoPhonetic::Convert("st"), "স্ত");
  EXPECT_EQ(BornoPhonetic::Convert("sn"), "স্ন");
  EXPECT_EQ(BornoPhonetic::Convert("sp"), "স্প");
  EXPECT_EQ(BornoPhonetic::Convert("sf"), "স্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("sm"), "স্ম");
  EXPECT_EQ(BornoPhonetic::Convert("sl"), "স্ল");
  EXPECT_EQ(BornoPhonetic::Convert("ShTh"), "ষ্ঠ");
  EXPECT_EQ(BornoPhonetic::Convert("Shph"), "ষ্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("Shk"), "ষ্ক");
  EXPECT_EQ(BornoPhonetic::Convert("ShT"), "ষ্ট");
  EXPECT_EQ(BornoPhonetic::Convert("ShN"), "ষ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("Shp"), "ষ্প");
  EXPECT_EQ(BornoPhonetic::Convert("Shf"), "ষ্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("Shm"), "ষ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("SHTh"), "ষ্ঠ");
  EXPECT_EQ(BornoPhonetic::Convert("SHph"), "ষ্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("SHk"), "ষ্ক");
  EXPECT_EQ(BornoPhonetic::Convert("SHT"), "ষ্ট");
  EXPECT_EQ(BornoPhonetic::Convert("SHN"), "ষ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("SHp"), "ষ্প");
  EXPECT_EQ(BornoPhonetic::Convert("SHf"), "ষ্ফ");
  EXPECT_EQ(BornoPhonetic::Convert("SHm"), "ষ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("Sn"), "শ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("Sm"), "শ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("Sl"), "শ্ল");
  EXPECT_EQ(BornoPhonetic::Convert("hN"), "হ্ণ");
  EXPECT_EQ(BornoPhonetic::Convert("hn"), "হ্ন");
  EXPECT_EQ(BornoPhonetic::Convert("hm"), "হ্ম");
  EXPECT_EQ(BornoPhonetic::Convert("hl"), "হ্ল");
}

SUBORNO_TEST(BornoPhonetic, ConsecutiveKarNormalizationAndEscapes) {
  // Consecutive vowel signs after consonant: k + a + i -> কাই
  EXPECT_EQ(BornoPhonetic::Convert("kai"), "কাই");
  EXPECT_EQ(BornoPhonetic::Convert("bhai"), "ভাই");

  // Backslash escape rules
  EXPECT_EQ(BornoPhonetic::Convert("ami\\"), "আমি\\");
  EXPECT_EQ(BornoPhonetic::Convert("english\\\\"), "english");
  EXPECT_EQ(BornoPhonetic::Convert("a\\\\ami"), "aআমি");
}

SUBORNO_TEST(BornoPhonetic, AutoCorrectIntegration) {
  AutoCorrectDictionary dict;
  EXPECT_TRUE(dict.LoadFromFile(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  EXPECT_TRUE(dict.Size() > 300);

  EXPECT_EQ(BornoPhonetic::Convert(":)", &dict, true), ":)");
  EXPECT_EQ(BornoPhonetic::Convert("xD", &dict, true), "xD");
  EXPECT_EQ(BornoPhonetic::Convert("wifi", &dict, true), "ওয়াইফাই");
  EXPECT_EQ(BornoPhonetic::Convert("wifi", &dict, false), "ওইফি");
}
