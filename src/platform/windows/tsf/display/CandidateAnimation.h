// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Pure show-animation math for the candidate popup, kept free of
// Win32 so the portable test suite can pin the contract: a short
// ease-out slide+fade on the hidden->shown edge only, never a
// re-animation per keystroke, and no motion at all when the user
// turned the sliding effect off or Windows client-area animation
// (the reduced-motion signal) is disabled.

#ifndef SUBORNO_TSF_DISPLAY_CANDIDATE_ANIMATION_H
#define SUBORNO_TSF_DISPLAY_CANDIDATE_ANIMATION_H

#include <cmath>

namespace suborno::tsf::candidate_anim {

// ~140 ms: long enough to read as a slide/fade, short enough that a
// popup shown on nearly every word never feels like it lags typing.
inline constexpr unsigned kDurationMs = 140;
inline constexpr unsigned kFrameMs = 15;
// 96-DPI logical pixels below the target the slide starts from.
inline constexpr int kSlidePx = 10;
// Fade start. 180/255 was imperceptible in the owner's video proof;
// half opacity reads clearly without hiding the candidates.
inline constexpr unsigned char kStartAlpha = 128;

// The one gate every show path must pass. wasShown is the
// per-keystroke guard: new candidates or a moved caret while the
// list is already visible snap instantly instead of re-animating.
constexpr bool ShouldAnimate(bool wasShown, bool slidingEnabled,
                             bool clientAreaAnimationEnabled) noexcept {
  return !wasShown && slidingEnabled && clientAreaAnimationEnabled;
}

struct Frame {
  int offsetPx = 0; // remaining slide distance below the target
  unsigned char alpha = 255;
  bool finished = true;
};

// Ease-out cubic: fast start (instant feedback), gentle landing.
inline Frame FrameAt(unsigned elapsedMs, int slidePxScaled) noexcept {
  if (elapsedMs >= kDurationMs) {
    return {.offsetPx = 0, .alpha = 255, .finished = true};
  }
  const double t = static_cast<double>(elapsedMs) / static_cast<double>(kDurationMs);
  const double remaining = 1.0 - t;
  const double eased = 1.0 - (remaining * remaining * remaining);
  const int offset = static_cast<int>(std::lround(slidePxScaled * (1.0 - eased)));
  const auto alpha =
      static_cast<unsigned char>(std::lround(kStartAlpha + ((255 - kStartAlpha) * eased)));
  return {.offsetPx = offset, .alpha = alpha, .finished = false};
}

} // namespace suborno::tsf::candidate_anim

#endif // SUBORNO_TSF_DISPLAY_CANDIDATE_ANIMATION_H
