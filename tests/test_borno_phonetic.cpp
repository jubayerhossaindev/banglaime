// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/BornoPhonetic.h"
#include "../src/engine/Dictionary.h"

#include <iterator>
#include <string>
#include <string_view>
#include <utility>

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
  static constexpr std::pair<std::string_view, std::string_view> kCases[] = {
      {"kkhN", "ক্ষ্ণ"},
      {"kShN", "ক্ষ্ণ"},
      {"kkhm", "ক্ষ্ম"},
      {"kShm", "ক্ষ্ম"},
      {"kxN", "ক্ষ্ণ"},
      {"kxm", "ক্ষ্ম"},
      {"kkh", "ক্ষ"},
      {"kSh", "ক্ষ"},
      {"ksh", "ক্শ"},
      {"kx", "ক্ষ"},
      {"kk", "ক্ক"},
      {"kT", "ক্ট"},
      {"kt", "ক্ত"},
      {"km", "ক্ম"},
      {"kl", "ক্ল"},
      {"ks", "ক্স"},
      {"ghn", "ঘ্ন"},
      {"Ghn", "ঘ্ন"},
      {"gdh", "গ্ধ"},
      {"Gdh", "গ্ধ"},
      {"gN", "গ্ণ"},
      {"GN", "গ্ণ"},
      {"gn", "গ্ন"},
      {"Gn", "গ্ন"},
      {"gm", "গ্ম"},
      {"Gm", "গ্ম"},
      {"gl", "গ্ল"},
      {"Gl", "গ্ল"},
      {"gg", "জ্ঞ"},
      {"GG", "জ্ঞ"},
      {"Gg", "জ্ঞ"},
      {"gG", "জ্ঞ"},
      {"nch", "ঞ্ছ"},
      {"njh", "ঞ্ঝ"},
      {"ndh", "ন্ধ"},
      {"nTh", "ন্ঠ"},
      {"nth", "ন্থ"},
      {"nj", "ঞ্জ"},
      {"nn", "ন্ন"},
      {"nm", "ন্ম"},
      {"nd", "ন্দ"},
      {"nT", "ন্ট"},
      {"nD", "ন্ড"},
      {"nt", "ন্ত"},
      {"ns", "ন্স"},
      {"nc", "ঞ্চ"},
      {"NgkSh", "ঙ্ক্ষ"},
      {"Ngkkh", "ঙ্ক্ষ"},
      {"NGch", "ঞ্ছ"},
      {"Nggh", "ঙ্ঘ"},
      {"Ngkh", "ঙ্খ"},
      {"NGjh", "ঞ্ঝ"},
      {"ngOI", "ঙ্গৈ"},
      {"ngOU", "ঙ্গৌ"},
      {"Ngkx", "ঙ্ক্ষ"},
      {"NGc", "ঞ্চ"},
      {"ngh", "ঙ্ঘ"},
      {"ngH", "ংহ"},
      {"Ngk", "ঙ্ক"},
      {"Ngx", "ঙ্ক্ষ"},
      {"Ngg", "ঙ্গ"},
      {"Ngm", "ঙ্ম"},
      {"NGj", "ঞ্জ"},
      {"NTh", "ণ্ঠ"},
      {"nkh", "ঙ্খ"},
      {"ngo", "ঙ্গ"},
      {"nga", "ঙ্গা"},
      {"ngi", "ঙ্গি"},
      {"ngI", "ঙ্গী"},
      {"ngu", "ঙ্গু"},
      {"ngU", "ঙ্গূ"},
      {"nge", "ঙ্গে"},
      {"ngO", "ঙ্গো"},
      {"NDh", "ণ্ঢ"},
      {"nsh", "নশ"},
      {"Ngr", "ঙ্র"},
      {"NGr", "ঞ্র"},
      {"Ng", "ঙ"},
      {"NG", "ঞ"},
      {"nk", "ঙ্ক"},
      {"NN", "ণ্ণ"},
      {"Nn", "ণ্ণ"},
      {"Nm", "ণ্ম"},
      {"NT", "ণ্ট"},
      {"ND", "ণ্ড"},
      {"cNG", "চ্ঞ"},
      {"cch", "চ্ছ"},
      {"cc", "চ্চ"},
      {"jjh", "জ্ঝ"},
      {"jNG", "জ্ঞ"},
      {"jj", "জ্জ"},
      {"tth", "ত্থ"},
      {"tn", "ত্ন"},
      {"tm", "ত্ম"},
      {"tt", "ত্ত"},
      {"TT", "ট্ট"},
      {"Tm", "ট্ম"},
      {"dhn", "ধ্ন"},
      {"dhm", "ধ্ম"},
      {"dgh", "দ্ঘ"},
      {"ddh", "দ্ধ"},
      {"dbh", "দ্ভ"},
      {"dv", "দ্ভ"},
      {"dm", "দ্ম"},
      {"dg", "দ্গ"},
      {"dd", "দ্দ"},
      {"DD", "ড্ড"},
      {"phl", "ফ্ল"},
      {"pT", "প্ট"},
      {"pt", "প্ত"},
      {"pn", "প্ন"},
      {"pp", "প্প"},
      {"pl", "প্ল"},
      {"ps", "প্স"},
      {"fl", "ফ্ল"},
      {"bdh", "ব্ধ"},
      {"bhl", "ভ্ল"},
      {"bj", "ব্জ"},
      {"bd", "ব্দ"},
      {"bb", "ব্ব"},
      {"bl", "ব্ল"},
      {"vl", "ভ্ল"},
      {"mth", "ম্থ"},
      {"mph", "ম্ফ"},
      {"mbh", "ম্ভ"},
      {"mpl", "মপ্ল"},
      {"mn", "ম্ন"},
      {"mp", "ম্প"},
      {"mv", "ম্ভ"},
      {"mm", "ম্ম"},
      {"ml", "ম্ল"},
      {"mb", "ম্ব"},
      {"mf", "ম্ফ"},
      {"Rg", "ড়্গ"},
      {"oZ", "অ্য"},
      {"lbh", "ল্ভ"},
      {"ldh", "ল্ধ"},
      {"lkh", "ল্খ"},
      {"lgh", "ল্ঘ"},
      {"lph", "ল্ফ"},
      {"lk", "ল্ক"},
      {"lg", "ল্গ"},
      {"lT", "ল্ট"},
      {"lD", "ল্ড"},
      {"lp", "ল্প"},
      {"lv", "ল্ভ"},
      {"lm", "ল্ম"},
      {"ll", "ল্ল"},
      {"lb", "ল্ব"},
      {"shch", "শ্ছ"},
      {"Sch", "শ্ছ"},
      {"skl", "স্ক্ল"},
      {"skh", "স্খ"},
      {"sth", "স্থ"},
      {"sph", "স্ফ"},
      {"shc", "শ্চ"},
      {"sht", "শ্ত"},
      {"shn", "শ্ন"},
      {"shm", "শ্ম"},
      {"spl", "স্প্ল"},
      {"shl", "শ্ল"},
      {"sk", "স্ক"},
      {"Sc", "শ্চ"},
      {"sT", "স্ট"},
      {"st", "স্ত"},
      {"sn", "স্ন"},
      {"sp", "স্প"},
      {"sf", "স্ফ"},
      {"sm", "স্ম"},
      {"sl", "স্ল"},
      {"ShTh", "ষ্ঠ"},
      {"Shph", "ষ্ফ"},
      {"Shk", "ষ্ক"},
      {"ShT", "ষ্ট"},
      {"ShN", "ষ্ণ"},
      {"Shp", "ষ্প"},
      {"Shf", "ষ্ফ"},
      {"Shm", "ষ্ম"},
      {"SHTh", "ষ্ঠ"},
      {"SHph", "ষ্ফ"},
      {"SHk", "ষ্ক"},
      {"SHT", "ষ্ট"},
      {"SHN", "ষ্ণ"},
      {"SHp", "ষ্প"},
      {"SHf", "ষ্ফ"},
      {"SHm", "ষ্ম"},
      {"Sn", "শ্ন"},
      {"Sm", "শ্ম"},
      {"Sl", "শ্ল"},
      {"hN", "হ্ণ"},
      {"hn", "হ্ন"},
      {"hm", "হ্ম"},
      {"hl", "হ্ল"},
  };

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
