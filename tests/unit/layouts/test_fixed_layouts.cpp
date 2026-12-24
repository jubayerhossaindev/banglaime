// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "FixedLayouts.h"
#include "Types.h"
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

SUBORNO_TEST(FixedLayouts, ProbhatRephAfterPreBaseKarConsumedReph) {
  // Traditional ি/ে typed right before '|' consumes that reph placeholder
  // (ি + | -> রি্, ে + | -> রে্). The next reph must still use its own
  // preceding key, not the consumed one's: q=দ and k=ক count for the reph
  // pass, so their reph moves in front (র্দ, র্ক) exactly as it does alone.
  // Regression: a count-based lookup shifted by the consumed placeholder
  // and produced রি্মদর্ / রে্মকর্ instead. (m=ম separates the two rephs so
  // the kar/phala swap stays out of this case.)
  EXPECT_EQ(FixedLayouts::ConvertProbhat("q|", TypingStyle::Traditional), "র্দ");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("i|mq|", TypingStyle::Traditional), "রি্মর্দ");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("[|mk|", TypingStyle::Traditional), "রে্মর্ক");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("i|mi|mq|", TypingStyle::Traditional), "রি্মরি্মর্দ");
  // Negative control: c=চ does not count for the Probhat reph pass, so its
  // reph stays behind it even after a consumed placeholder.
  EXPECT_EQ(FixedLayouts::ConvertProbhat("i|mc|", TypingStyle::Traditional), "রি্মচর্");
  // Normal style consumes nothing, so this ordering is unchanged.
  EXPECT_EQ(FixedLayouts::ConvertProbhat("i|q|", TypingStyle::Normal), "ির্র্দ");
}
