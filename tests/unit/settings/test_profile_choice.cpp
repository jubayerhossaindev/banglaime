// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "../../../src/platform/windows/tsf/ProfileChoice.h"
#include "test_framework.h"

namespace {
using suborno::tsf::ChoiceAction;
using suborno::tsf::IsCurrentObservation;
using suborno::tsf::ResolveChoice;

SUBORNO_TEST(ProfileChoice, ExplicitSelectionSupersedesQueuedCallbacksAcrossTickWrap) {
  EXPECT_TRUE(!IsCurrentObservation(30, 0xfffffff0U, 10));
  EXPECT_TRUE(!IsCurrentObservation(30, 10, 10));
  EXPECT_TRUE(IsCurrentObservation(30, 20, 10));
  EXPECT_TRUE(IsCurrentObservation(30, 0xfffffff0U, 0xffffff00U));
  EXPECT_TRUE(!IsCurrentObservation(11000, 1000, 0));
}

SUBORNO_TEST(ProfileChoice, SwitcherAndImmediateReactivationCannotConsumeEnglish) {
  // Run 51635598637: the switcher takes focus, then ActivateEx follows
  // Deactivate on the same Notepad thread just two milliseconds later.
  EXPECT_TRUE(ResolveChoice(0, true, false) == ChoiceAction::Hold);
  EXPECT_TRUE(ResolveChoice(2, true, true) == ChoiceAction::Hold);
  EXPECT_TRUE(ResolveChoice(1500, true, true) == ChoiceAction::English);
}

SUBORNO_TEST(ProfileChoice, ClosingWindowIsNotAnEnglishSelection) {
  EXPECT_TRUE(ResolveChoice(40, true, true) == ChoiceAction::Hold);
  EXPECT_TRUE(ResolveChoice(60, false, false) == ChoiceAction::Cancel);
  // Same PID, different top-level window or thread.
  EXPECT_TRUE(ResolveChoice(1600, true, false) == ChoiceAction::Cancel);
  EXPECT_TRUE(ResolveChoice(10000, true, true) == ChoiceAction::Cancel);
}
} // namespace
