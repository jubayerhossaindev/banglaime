// SPDX-License-Identifier: GPL-3.0-or-later
#include "KhiproEngine.h"
#include "test_framework.h"

using suborno::engine::KhiproEngine;

SUBORNO_TEST(Khipro, LoadsMimAndConvertsCompositionalWords) {
  KhiproEngine khipro;
  EXPECT_TRUE(khipro.LoadFromFile(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));
  EXPECT_TRUE(khipro.IsLoaded());

  EXPECT_EQ(khipro.Convert("ami"), "আমি");
  EXPECT_EQ(khipro.Convert("baxla"), "বাংলা");
  EXPECT_EQ(khipro.Convert("k"), "ক");
  EXPECT_EQ(khipro.Convert("t/"), "ৎ");
  EXPECT_EQ(khipro.Convert("12345"), "১২৩৪৫");
  EXPECT_EQ(khipro.Convert("."), "।");
}

SUBORNO_TEST(Khipro, ConjunctsAndDiacritics) {
  KhiproEngine khipro;
  EXPECT_TRUE(khipro.LoadFromFile(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));

  EXPECT_EQ(khipro.Convert("kkh"), "ক্ষ");
  EXPECT_EQ(khipro.Convert("kkh/"), "কখ");
  EXPECT_EQ(khipro.Convert("k;kh"), "কখ");
  EXPECT_EQ(khipro.Convert("kqqnf"), "ক্ণ");
  EXPECT_EQ(khipro.Convert("kr"), "ক্র");
  EXPECT_EQ(khipro.Convert("kz"), "ক্য");
  EXPECT_EQ(khipro.Convert("rrk"), "র্ক");
  EXPECT_EQ(khipro.Convert("rz"), "র‍্য");
  EXPECT_EQ(khipro.Convert("desh"), "দেশ");
}

SUBORNO_TEST(Khipro, InvalidByteDoesNotSwallowFollowingAscii) {
  KhiproEngine khipro;
  EXPECT_TRUE(khipro.LoadFromFile(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));

  // "\xC3" starts a 2-byte sequence but 'a' is not a continuation byte.
  // The invalid byte becomes U+FFFD and the 'a' must still be converted,
  // not consumed as part of the bogus sequence.
  const std::string input = std::string("\xC3", 1) + "a";
  const std::string expected = std::string("\xEF\xBF\xBD") + khipro.Convert("a");
  EXPECT_EQ(khipro.Convert(input), expected);
}
