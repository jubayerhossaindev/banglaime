// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "test_framework.h"
#include "tsf/display/CandidateAnimation.h"

#include <utility>

// Candidate show-animation contract (owner decision 2026-12-25):
// vertical list under the caret, ~140 ms slide+fade on the
// hidden->shown edge only, no re-animation per keystroke, and no
// motion when the sliding setting is off or Windows reduced-motion
// (client-area animation disabled) asks for none.

namespace anim = suborno::tsf::candidate_anim;

SUBORNO_TEST(CandidateAnimation, DurationIsAbout140Ms) {
  EXPECT_TRUE(anim::kDurationMs >= 120 && anim::kDurationMs <= 160);
  EXPECT_TRUE(anim::kFrameMs >= 10 && anim::kFrameMs <= 20);
}

SUBORNO_TEST(CandidateAnimation, OnlyHiddenToShownEdgeAnimates) {
  EXPECT_TRUE(anim::ShouldAnimate(false, true, true));
  // Already visible: new candidates / caret move snap, never re-animate.
  EXPECT_TRUE(!anim::ShouldAnimate(true, true, true));
  // Sliding setting off: instant show.
  EXPECT_TRUE(!anim::ShouldAnimate(false, false, true));
  // Reduced motion (SPI_GETCLIENTAREAANIMATION == FALSE): instant show.
  EXPECT_TRUE(!anim::ShouldAnimate(false, true, false));
  EXPECT_TRUE(!anim::ShouldAnimate(true, false, false));
}

SUBORNO_TEST(CandidateAnimation, FramesEaseOutToRest) {
  const int slide = anim::kSlidePx;
  const auto first = anim::FrameAt(0, slide);
  EXPECT_TRUE(!first.finished);
  EXPECT_EQ(first.offsetPx, slide);
  EXPECT_EQ(static_cast<int>(first.alpha), static_cast<int>(anim::kStartAlpha));
  // Fade must be perceptible (the old 180/255 start was not).
  EXPECT_TRUE(anim::kStartAlpha <= 160);

  int previousOffset = slide + 1;
  int previousAlpha = 0;
  for (unsigned elapsed = 0; elapsed < anim::kDurationMs; elapsed += anim::kFrameMs) {
    const auto frame = anim::FrameAt(elapsed, slide);
    EXPECT_TRUE(!frame.finished);
    EXPECT_TRUE(frame.offsetPx <= previousOffset);
    EXPECT_TRUE(std::cmp_greater_equal(frame.alpha, previousAlpha));
    previousOffset = frame.offsetPx;
    previousAlpha = static_cast<int>(frame.alpha);
  }
  const auto done = anim::FrameAt(anim::kDurationMs, slide);
  EXPECT_TRUE(done.finished);
  EXPECT_EQ(done.offsetPx, 0);
  EXPECT_EQ(static_cast<int>(done.alpha), 255);
  const auto late = anim::FrameAt(anim::kDurationMs + 500, slide);
  EXPECT_TRUE(late.finished && late.offsetPx == 0 && late.alpha == 255);
}
