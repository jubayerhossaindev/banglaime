// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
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

SUBORNO_TEST(Khipro, RejectsMalformedSpecsWithoutLosingLastValidRules) {
  KhiproEngine khipro;
  const std::string validSpec = R"mim((map (base ("a" "আ"))) (state (init (base))))mim";

  EXPECT_TRUE(khipro.LoadFromSpec(validSpec));
  EXPECT_EQ(khipro.Convert("a"), "আ");

  EXPECT_FALSE(khipro.LoadFromSpec(")"));
  EXPECT_EQ(khipro.Convert("a"), "আ");

  const std::string invalidEscapeSpec = R"mim((map (base ("a" "bad\q"))) (state (init (base))))mim";
  EXPECT_FALSE(khipro.LoadFromSpec(invalidEscapeSpec));
  EXPECT_EQ(khipro.Convert("a"), "আ");

  EXPECT_FALSE(khipro.LoadFromSpec("(map (base (\"a\" \"আ\"))"));
  EXPECT_EQ(khipro.Convert("a"), "আ");

  const std::string excessiveNesting(130, '(');
  const std::string nestedSpec = excessiveNesting + std::string(130, ')');
  EXPECT_FALSE(khipro.LoadFromSpec(nestedSpec));
  EXPECT_EQ(khipro.Convert("a"), "আ");

  const std::string oversizedSpec((16U * 1024U * 1024U) + 1U, ' ');
  EXPECT_FALSE(khipro.LoadFromSpec(oversizedSpec));
  EXPECT_EQ(khipro.Convert("a"), "আ");
}
