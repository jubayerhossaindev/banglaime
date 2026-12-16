// SPDX-License-Identifier: GPL-3.0-or-later
#include "FixedLayouts.h"
#include "test_framework.h"

using suborno::engine::FixedLayouts;
using suborno::engine::TypingStyle;

SUBORNO_TEST(FixedLayouts, NationalNormalAndTraditional) {
  // Normal (Unicode order): ক + া + ম + র -> "কামর" ("jfmv"), "বাংলা" -> h + f + Q + V + f ->
  // "বাংলা"
  EXPECT_EQ(FixedLayouts::ConvertNational("hfQVf", TypingStyle::Normal), "বাংলা");
  EXPECT_EQ(FixedLayouts::ConvertNational("jdWc", TypingStyle::Normal), "কিয়ে");
  EXPECT_EQ(FixedLayouts::ConvertNational("jcf", TypingStyle::Normal), "কো");

  // Traditional (pre-base kar): d + j -> কি, c + j + f -> কো
  EXPECT_EQ(FixedLayouts::ConvertNational("dj", TypingStyle::Traditional), "কি");
  EXPECT_EQ(FixedLayouts::ConvertNational("cjf", TypingStyle::Traditional), "কো");
  EXPECT_EQ(FixedLayouts::ConvertNational("cjX", TypingStyle::Traditional), "কৌ");

  // Bug fix verification: 3-consonant conjunct cluster with Traditional pre-base kar!
  // ক + ্ + ষ + ্ + ম = j + g + N + g + m -> ক্ষ্ম, with pre-base 'd' -> ক্ষ্মি
  EXPECT_EQ(FixedLayouts::ConvertNational("djgNgm", TypingStyle::Traditional), "ক্ষ্মি");
  // Composite ো over 2-consonant conjunct: c + k + g + v + f -> ত্রো
  EXPECT_EQ(FixedLayouts::ConvertNational("ckgvf", TypingStyle::Traditional), "ত্রো");

  // Reph & phala reordering
  EXPECT_EQ(FixedLayouts::ConvertNational("jmA", TypingStyle::Normal), "কর্ম");
  EXPECT_EQ(FixedLayouts::ConvertNational("jz", TypingStyle::Normal), "ক্র");
  EXPECT_EQ(FixedLayouts::ConvertNational("jdz", TypingStyle::Normal), "ক্রি");
}

SUBORNO_TEST(FixedLayouts, ProbhatNormalAndTraditional) {
  // Probhat: k=ক, a=া, m=ম, r=র, L=ং, M=ঙ, l=ল, /=্, i=ি, [=ে, ]=ো
  EXPECT_EQ(FixedLayouts::ConvertProbhat("baLla", TypingStyle::Normal), "বাংলা");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("baMla", TypingStyle::Normal), "বাঙলা");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("ki", TypingStyle::Normal), "কি");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("ik", TypingStyle::Traditional), "কি");

  // 3-consonant conjunct with Traditional pre-base ি in Probhat:
  // ক + ্ + ষ + ্ + ম = k / S / m -> ক্ষ্ম; i + k/S/m -> ক্ষ্মি
  EXPECT_EQ(FixedLayouts::ConvertProbhat("ik/S/m", TypingStyle::Traditional), "ক্ষ্মি");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("[k", TypingStyle::Traditional), "কে");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("k[a", TypingStyle::Normal), "কো");
}

SUBORNO_TEST(FixedLayouts, NonAsciiInputPassesThrough) {
  // Regression: non-ASCII bytes were reinterpreted as U+00xx (mojibake).
  // They must pass through as the decoded code points.
  EXPECT_EQ(FixedLayouts::ConvertNational("ক", TypingStyle::Normal), "ক");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("ক", TypingStyle::Normal), "ক");
  // National 'j' is ক: Bengali input followed by a mapped key.
  EXPECT_EQ(FixedLayouts::ConvertNational("কj", TypingStyle::Normal), "কক");
}
