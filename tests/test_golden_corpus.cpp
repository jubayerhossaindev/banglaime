// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/ImeEngine.h"

#include <sstream>
#include <string>
#include <vector>

using namespace suborno::engine;

namespace {
std::string ConvertSentenceWordByWord(ImeEngine& ime, const std::string& input) {
  std::string out;
  std::string token;
  for (char c : input) {
    if (c == ' ') {
      if (!token.empty()) {
        out += ime.ConvertString(token, true);
        token.clear();
      }
      out.push_back(' ');
    } else {
      token.push_back(c);
    }
  }
  if (!token.empty()) {
    out += ime.ConvertString(token, true);
  }
  return out;
}
}  // namespace

SUBORNO_TEST(GoldenCorpus, BanglaSentencesAndProperNouns) {
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/bn-khipro.mim")));

  // Borno Phonetic corpus
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "amar sOnar bangla."), "আমার সোনার বাংলা।");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "dhaka 1205"), "ঢাকা ১২০৫");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "suborrNo kotha."), "সুবর্ণ কথা।");

  // Avro Phonetic corpus
  ime.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "amar sonar bangla"), "আমার সোনার বাংলা");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "amar sonar bangla "), "আমার সোনার বাংলা ");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "ami banglay gan gai."), "আমি বাংলায় গান গাই।");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "robIndronath Thakur"), "রবীন্দ্রনাথ ঠাকুর");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "wikipedia :D"), "উইকিপেডিয়া :D");
}

SUBORNO_TEST(GoldenCorpus, ConjunctsAndMixedTyping) {
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));

  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_EQ(ime.ConvertString("kkhomota"), "ক্ষমতা");
  EXPECT_EQ(ime.ConvertString("shikkha"), "শিক্ষা");
  EXPECT_EQ(ime.ConvertString("bijNGan"), "বিজ্ঞান");
  EXPECT_EQ(ime.ConvertString("hello\\\\"), "hello");
  EXPECT_EQ(ime.ConvertString("bangla\\"), "বাংলা\\");

  ime.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_EQ(ime.ConvertString("biggan"), "বিজ্ঞান");
  EXPECT_EQ(ime.ConvertString("onno"), "অন্ন");
  EXPECT_EQ(ime.ConvertString("shoNgkho"), "শঙ্খ");
}
