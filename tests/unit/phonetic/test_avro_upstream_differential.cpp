// SPDX-License-Identifier: GPL-3.0-or-later
// Differential test against JayedAhsan/BornoTSF's pinned Avro parser.
// The reference header is test-only; production code does not depend on it.

#include "test_framework.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wbitwise-instead-of-logical"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wunused-private-field"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "AvroPhonetic.hpp" // tests/upstream_reference (SYSTEM include)
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "AvroPhonetic.h"

#if defined(_MSC_VER)
// The pinned upstream uses std::tolower(int) as a char transform callback.
// Its original template instantiation triggers C4244 in this test-only TU.
#pragma warning(disable : 4244)
#endif

#include <cstddef>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

bool HasKnownUpstreamDecimalEightDefect(std::string_view input) {
  // The pinned upstream Number() omits "8". Its decimal branch therefore
  // differs for values such as "0.8". Suborno intentionally fixes this bug;
  // these sequences are asserted separately in test_avro_phonetic.cpp.
  const size_t decimal = input.find('.');
  return decimal != std::string_view::npos && decimal + 1 < input.size() &&
         input[decimal + 1] == '8';
}

void CompareAvroInput(::AvroPhonetic &upstream, suborno::engine::AvroPhonetic &current,
                      const std::string &input, size_t *compared) {
  if (HasKnownUpstreamDecimalEightDefect(input)) {
    return;
  }

  const std::string expected = upstream.Convert(input);
  const std::string actual = current.Convert(input, nullptr, false);
  if (actual != expected) {
    std::cerr << "[AVRO PARITY] input='" << input << "' upstream='" << expected << "' current='"
              << actual << "'\n";
  }
  EXPECT_EQ(actual, expected);
  ++(*compared);
}

} // namespace

SUBORNO_TEST(AvroPhonetic, DifferentialAgainstPinnedUpstreamKeySpace) {
  // Pinned source:
  // JayedAhsan/BornoTSF@2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5
  //
  // Upstream autocorrect is stubbed off by tests/support/AutoCorrectMap.hpp. This
  // compares the transliteration engine only and excludes only the documented
  // upstream decimal-eight bug, whose corrected behavior has explicit tests.
  ::AvroPhonetic upstream;
  suborno::engine::AvroPhonetic current;
  constexpr std::string_view alphabet =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,?!-` ";

  size_t compared = 0;
  for (const char first : alphabet) {
    CompareAvroInput(upstream, current, std::string(1, first), &compared);
    for (const char second : alphabet) {
      std::string pair;
      pair.push_back(first);
      pair.push_back(second);
      CompareAvroInput(upstream, current, pair, &compared);
      for (const char third : alphabet) {
        std::string triple = pair;
        triple.push_back(third);
        CompareAvroInput(upstream, current, triple, &compared);
      }
    }
  }
  EXPECT_TRUE(compared >= 300000);
}

SUBORNO_TEST(AvroPhonetic, DifferentialCommonBanglaWordsAndNumbers) {
  ::AvroPhonetic upstream;
  suborno::engine::AvroPhonetic current;
  constexpr std::string_view corpus[] = {
      "ami",         "tumi",         "bangla", "amar",        "sOnar",      "shadhinota",
      "brriShTi",    "kShoma",       "jibon",  "shikkha",     "bhalobasha", "Dhaka",
      "Bangladesh",  "kothay",       "shobdo", "protibad",    "0123456789", "123456",
      "2026",        "3.14",         "12.34",  "hello-world", "foo_bar",    "AmiBanglayGaanGai",
      "programming", "AvroPhonetic", "Zakat",  "Allah",       "shubho",     "projukti",
      "keyboard",    "input-method"};
  size_t compared = 0;
  for (const auto input : corpus) {
    CompareAvroInput(upstream, current, std::string(input), &compared);
  }
  EXPECT_EQ(compared, std::size(corpus));
}
