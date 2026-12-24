// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "ImeEngine.h"
#include "Types.h"
#include "test_framework.h"

#include <string>

using namespace suborno::engine;

namespace {
std::string ConvertSentenceWordByWord(const ImeEngine &ime, const std::string &input) {
  std::string out;
  std::string token;
  for (const char c : input) {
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
} // namespace

SUBORNO_TEST(GoldenCorpus, BanglaSentencesAndProperNouns) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));

  // Borno Phonetic corpus
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "amar sOnar bangla."), "আমার সোনার বাংলা।");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "dhaka 1205"), "ঢাকা ১২০৫");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "suborrNo kotha."), "সুবর্ণ কথা।");

  // Avro Phonetic corpus
  ime.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "ami banglay gan gai."), "আমি বাংলায় গান গাই।");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "robIndronath Thakur"), "রবীন্দ্রনাথ ঠাকুর");
  EXPECT_EQ(ConvertSentenceWordByWord(ime, "wikipedia :D"), "উইকিপিডিয়া :D");
}

SUBORNO_TEST(GoldenCorpus, ConjunctsAndMixedTyping) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));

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
  // Own-authored auto-correct list (docs/AUTOCORRECT_WORDLIST.md)
  EXPECT_EQ(ime.ConvertString("dhaka"), "ঢাকা");
  EXPECT_EQ(ime.ConvertString("computer"), "কম্পিউটার");
  EXPECT_EQ(ime.ConvertString("internet"), "ইন্টারনেট");
}
