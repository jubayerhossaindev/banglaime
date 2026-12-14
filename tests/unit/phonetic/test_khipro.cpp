// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "KhiproEngine.h"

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
