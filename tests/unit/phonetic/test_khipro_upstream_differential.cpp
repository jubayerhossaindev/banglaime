// SPDX-License-Identifier: GPL-3.0-or-later
// Differential verification against pinned upstream BornoTSF Khipro MIM parser.

#include "test_framework.h"
#include "KhiproEngine.h"
#include "upstream_reference/khipro/mim_engine.h"

#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

std::string ReadKhiproSpec() {
  std::ifstream file(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim"),
                     std::ios::binary);
  EXPECT_TRUE(file.good());
  return std::string(std::istreambuf_iterator<char>(file),
                     std::istreambuf_iterator<char>());
}

void CompareKhiproInput(khipro::KhiproEngine& upstream,
                        suborno::engine::KhiproEngine& current,
                        const std::string& input,
                        size_t* compared) {
  const std::string expected = upstream.Convert(input);
  const std::string actual = current.Convert(input);
  if (actual != expected) {
    std::cerr << "[KHIPRO PARITY] input='" << input
              << "' upstream='" << expected
              << "' current='" << actual << "'\n";
  }
  EXPECT_EQ(actual, expected);
  ++(*compared);
}

}  // namespace

SUBORNO_TEST(Khipro, DifferentialAgainstPinnedUpstreamKeySpace) {
  // Both parsers consume the exact same upstream bn-khipro.mim asset.
  // The Suborno asset SHA matches upstream commit
  // JayedAhsan/BornoTSF@2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5.
  const std::string spec = ReadKhiproSpec();
  khipro::KhiproEngine upstream(spec);
  suborno::engine::KhiproEngine current;
  EXPECT_TRUE(current.LoadFromSpec(spec));
  EXPECT_TRUE(current.IsLoaded());

  constexpr std::string_view alphabet =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./;[]{}";
  size_t compared = 0;

  for (const char first : alphabet) {
    CompareKhiproInput(upstream, current, std::string(1, first), &compared);
    for (const char second : alphabet) {
      std::string pair;
      pair.push_back(first);
      pair.push_back(second);
      CompareKhiproInput(upstream, current, pair, &compared);
      for (const char third : alphabet) {
        std::string triple = pair;
        triple.push_back(third);
        CompareKhiproInput(upstream, current, triple, &compared);
      }
    }
  }

  constexpr std::string_view corpus[] = {
      "ami",
      "baxla",
      "bangla",
      "kkh",
      "kkh/",
      "k;kh",
      "kqqnf",
      "kr",
      "kz",
      "rrk",
      "rz",
      "desh",
      "12345",
      "t/",
      ".",
      " ",
      "aami",
      "bhalobasha",
      "shikkha",
      "kShoma",
      "jibon",
      "protibad",
      "inputmethod",
      "keyboard",
      "keyboard-layout",
      "ra/ka",
      "khipro",
  };
  for (const auto input : corpus) {
    CompareKhiproInput(upstream, current, std::string(input), &compared);
  }

  constexpr size_t alphabetSize = alphabet.size();
  constexpr size_t curatedCases = sizeof(corpus) / sizeof(corpus[0]);
  const size_t expectedCases = alphabetSize + alphabetSize * alphabetSize +
                               alphabetSize * alphabetSize * alphabetSize + curatedCases;
  EXPECT_EQ(compared, expectedCases);
}
