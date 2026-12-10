// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/KhiproEngine.h"

using suborno::engine::KhiproEngine;

SUBORNO_TEST(Khipro, LoadsMimAndConvertsCompositionalWords) {
  KhiproEngine khipro;
  EXPECT_TRUE(khipro.LoadFromFile(suborno::test::AssetPath("layouts/bn-khipro.mim")));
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
  EXPECT_TRUE(khipro.LoadFromFile(suborno::test::AssetPath("layouts/bn-khipro.mim")));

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

SUBORNO_TEST(Khipro, RejectsMalformedAndExcessivelyNestedSpecs) {
  KhiproEngine khipro;
  EXPECT_FALSE(khipro.LoadFromSpec(")"));
  EXPECT_FALSE(khipro.LoadFromSpec("(input-method bn khipro))"));
  EXPECT_FALSE(khipro.LoadFromSpec("(input-method bn khipro"));
  EXPECT_FALSE(khipro.LoadFromSpec(R"((input-method bn khipro) (title "bad\q"))"));

  std::string deeplyNested(129, '(');
  deeplyNested += "x";
  deeplyNested.append(129, ')');
  EXPECT_FALSE(khipro.LoadFromSpec(deeplyNested));
  EXPECT_FALSE(khipro.IsLoaded());
}

SUBORNO_TEST(Khipro, PreservesLastKnownGoodLayoutWhenReplacementSpecIsInvalid) {
  KhiproEngine khipro;
  EXPECT_TRUE(khipro.LoadFromFile(suborno::test::AssetPath("layouts/bn-khipro.mim")));
  EXPECT_EQ(khipro.Convert("ami"), "আমি");

  EXPECT_FALSE(khipro.LoadFromSpec(")"));
  EXPECT_TRUE(khipro.IsLoaded());
  EXPECT_EQ(khipro.Convert("ami"), "আমি");

  EXPECT_FALSE(khipro.LoadFromSpec(std::string(16u * 1024u * 1024u + 1u, 'x')));
  EXPECT_TRUE(khipro.IsLoaded());
  EXPECT_EQ(khipro.Convert("ami"), "আমি");
}
