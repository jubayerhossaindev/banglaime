#include "CompositionEngine.h"
#include "test_framework.h"

using suborno::engine::CompositionEngine;

SUBORNO_TEST(Composition, AppendBackspaceAndCommit) {
  CompositionEngine composition;
  composition.Append('a');
  composition.Append('m');
  EXPECT_TRUE(composition.State().composing);
  EXPECT_TRUE(composition.Backspace());
  composition.SetComposed("ক");
  std::string committed = composition.Commit();
  EXPECT_EQ(committed, "ক");
  // Commit must clear the composition: a second commit yields nothing.
  EXPECT_EQ(composition.Commit(), "");
}