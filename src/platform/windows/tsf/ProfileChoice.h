// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_PLATFORM_WINDOWS_TSF_PROFILE_CHOICE_H
#define SUBORNO_PLATFORM_WINDOWS_TSF_PROFILE_CHOICE_H

#include <cstdint>

namespace suborno::tsf {

enum class ChoiceAction : std::uint8_t { Hold, Cancel, English };

// GetMessageTime wraps at 32 bits. Compare ages, not absolute timestamps.
// Explicit choices take precedence over queued events in the same tick.
constexpr bool IsCurrentObservation(std::uint32_t now, std::uint32_t posted,
                                    std::uint32_t explicitChoice) {
  return now - posted < 10000 && (explicitChoice == 0 || now - posted < now - explicitChoice);
}

// A switcher can briefly take focus. Closing a window can produce the
// same English profile observation, even if its process stays alive.
// Use the same decision for focus, foreground, retries and timer ticks.
constexpr ChoiceAction ResolveChoice(std::uint32_t ageMs, bool sourceAlive, bool sameForeground) {
  if (!sourceAlive || ageMs >= 10000) {
    return ChoiceAction::Cancel;
  }
  if (ageMs < 1500) {
    return ChoiceAction::Hold;
  }
  return sameForeground ? ChoiceAction::English : ChoiceAction::Cancel;
}

} // namespace suborno::tsf

#endif // SUBORNO_PLATFORM_WINDOWS_TSF_PROFILE_CHOICE_H
