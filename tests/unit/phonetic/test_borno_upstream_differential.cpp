// SPDX-License-Identifier: GPL-3.0-or-later
// Differential test: production Borno Phonetic vs the in-repo reference
// header (tests/upstream_reference/BornoPhonetic.hpp).
//
// LIMITATION (documented, not hidden): unlike the Avro differential,
// whose oracle is pinned to a JayedAhsan/BornoTSF commit, this Borno
// oracle is an in-repo copy with no pinned upstream revision recorded.
// A green run therefore proves parity against this copy and guards
// against production drift -- it is NOT proof of parity with upstream
// BornoTSF. Pinning the oracle to a verified upstream commit remains
// open work.

#include "test_framework.h"

#include <string>

// The reference header expects the host to provide getAutoCorrect; the
// differential runs without autocorrect on both sides. Use Suborno's own
// shared inline stub from tests/support/ (same as the Avro differential):
// a non-inline definition here collides with the inline one under MSVC
// (LNK2005), even though ELF linkers accept the strong+weak pair.
#include "AutoCorrectMap.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-compare"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "BornoPhonetic.hpp" // tests/upstream_reference (SYSTEM include)
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "BornoPhonetic.h"

#include <cstddef>
#include <iostream>

SUBORNO_TEST(BornoPhonetic, DifferentialAgainstInRepoReferenceHeader) {
  bornoPhonetic reference;
  const suborno::engine::BornoPhonetic production;

  // Same keyspace shape as the Avro differential: letters, digits and
  // common punctuation, all 1-3 character combinations.
  const std::string alphabet =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,;:!?'-()";

  std::size_t total = 0;
  std::size_t mismatches = 0;
  const auto check = [&](const std::string &input) {
    ++total;
    const std::string expected = reference.Convert(input);
    const std::string actual = production.Convert(input);
    if (expected != actual) {
      ++mismatches;
      if (mismatches <= 10) {
        std::cerr << "Borno differential mismatch '" << input << "': reference '" << expected
                  << "', production '" << actual << "'\n";
      }
    }
  };

  for (const char a : alphabet) {
    check(std::string(1, a));
    for (const char b : alphabet) {
      check(std::string{a, b});
      for (const char c : alphabet) {
        check(std::string{a, b, c});
      }
    }
  }

  std::cout << "Borno differential: " << total << " inputs, " << mismatches << " mismatches\n";
  EXPECT_TRUE(total >= 300000);
  EXPECT_TRUE(mismatches == 0);
}
