// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "CompositionEngine.h"
#include "test_framework.h"

using suborno::engine::CompositionEngine;

SUBORNO_TEST(Composition, AppendBackspaceAndCommit) {
  CompositionEngine composition;
  composition.Append('a');
  composition.Append('m');
  EXPECT_TRUE(composition.State().composing);
  EXPECT_TRUE(composition.Backspace());
  composition.SetComposed("আ");
  const std::string committed = composition.Commit();
  EXPECT_EQ(committed, "আ");
  EXPECT_FALSE(composition.State().composing);
  EXPECT_TRUE(composition.State().rawKeys.empty());
  // Committing again with nothing composed yields an empty string.
  EXPECT_EQ(composition.Commit(), "");
}

SUBORNO_TEST(Composition, CancelDiscardsComposedText) {
  CompositionEngine composition;
  composition.Append('a');
  composition.SetComposed("আ");
  composition.Cancel();
  EXPECT_EQ(composition.Commit(), "");
}
