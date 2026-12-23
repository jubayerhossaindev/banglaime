// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Golden regression test for the Khipro converter: every 1-3 character
// input over the typing alphabet is pinned by digest (see
// tests/golden_digest.h), and common words are pinned as explicit
// input/output pairs. The converter loads the shipped bn-khipro.mim
// layout asset, exactly as production does.

#include "KhiproEngine.h"
#include "golden_digest.h"
#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace {

// One digest per leading character of kAlphabet, in alphabet order.
constexpr std::string_view kAlphabet =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./;[]{}";
constexpr std::array<std::uint64_t, 69> kExpectedDigests = {
    0x81a05e61cc83c0c7ULL, 0xfe402f4091954242ULL, 0x8e1aeb412dc92b12ULL, 0x10ccfe530ce8f199ULL,
    0x7c0250b31b55f9b4ULL, 0x46b40dc6eb511477ULL, 0x3ff5480db5c71081ULL, 0x13a271dca2f6b2f5ULL,
    0x12a49e138163823dULL, 0x00db359b746c1223ULL, 0xa203cd9c8566b563ULL, 0xac1faea89915cbd1ULL,
    0xd95ae96427fae16bULL, 0x16f7495df4f7d875ULL, 0x15df8b13f5f00b09ULL, 0x95407ef643c9f22cULL,
    0xdfa740192a99e425ULL, 0xf741d58fe0cb7c91ULL, 0xdf56a1783a401bebULL, 0x4b786ff99ebb94ecULL,
    0x33f8bcf483cf1f63ULL, 0x0f085ca1cb37b74bULL, 0xe14b45c812e9ada3ULL, 0x9363bcb9026567a9ULL,
    0xc74111b88cd2df05ULL, 0xf240eca700621a01ULL, 0x5ff887df2c9b17aeULL, 0xfcae7259915a9888ULL,
    0x7c3191a4d32e8baaULL, 0x67ec2f76fb584ea0ULL, 0x5000301a38b280a6ULL, 0x9223cb1357425270ULL,
    0xb6b829bbb8ba57daULL, 0xaaf549a241da8568ULL, 0xe06fe23f3b7f5a5eULL, 0x9cc38f7250f2ecd8ULL,
    0x633a5b17da7ee3aaULL, 0xdb2d20fe0eeb9680ULL, 0x5594520bc2e9d8a6ULL, 0xc03f762feee02130ULL,
    0x1bf6b4b8f4a60ebaULL, 0x394c22a645eb0158ULL, 0x40e97d8b68c0824eULL, 0x452f430d4e4d2168ULL,
    0x183a2af74577590aULL, 0x91d2dba979f51740ULL, 0xed4b13a6dcf01f46ULL, 0xf8dbddd4eaf5edb0ULL,
    0x1cc2672c1a3e3f9aULL, 0xdbc54886bde0a368ULL, 0xe13e0ad12470dc1eULL, 0x111441b26d654e18ULL,
    0xc226395e007e9012ULL, 0x63b20d1e4c3f1344ULL, 0xeddb473a1196b24eULL, 0x2f2e4873f478853cULL,
    0xbf156bfdf3e4b542ULL, 0x730f204026581eecULL, 0x0eb1a4d129bc1bc6ULL, 0xd858ca298e999184ULL,
    0x8b163349c3c3b792ULL, 0x5f58850a669a1164ULL, 0x6fb03225c613d9e2ULL, 0xe928e38638de793eULL,
    0xb0e6f212297b844aULL, 0xae67eeada838588aULL, 0x4c68cd3769977346ULL, 0xf908fcf2157d47caULL,
    0xfcec7d57eb83eec6ULL,
};

std::string ReadKhiproSpec() {
  std::ifstream file(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim"), std::ios::binary);
  EXPECT_TRUE(file.good());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

suborno::engine::KhiproEngine LoadConverter() {
  suborno::engine::KhiproEngine converter;
  EXPECT_TRUE(converter.LoadFromSpec(ReadKhiproSpec()));
  EXPECT_TRUE(converter.IsLoaded());
  return converter;
}

} // namespace

SUBORNO_TEST(Khipro, GoldenKeySpace) {
  const suborno::engine::KhiproEngine converter = LoadConverter();
  const std::size_t compared = suborno::test::ExpectGoldenKeySpace3(
      kAlphabet, [&converter](const std::string &input) { return converter.Convert(input); },
      kExpectedDigests.data(), "khipro");
  // 69 + 69^2 + 69^3: the full 1-3 character key space.
  EXPECT_EQ(compared, std::size_t{333339});
}

SUBORNO_TEST(Khipro, GoldenCommonWords) {
  const suborno::engine::KhiproEngine converter = LoadConverter();
  constexpr std::array<std::pair<std::string_view, std::string_view>, 27> kCorpus = {
      {
          {"ami", "আমি"},
          {"baxla", "বাংলা"},
          {"bangla", "বাঙলা"},
          {"kkh", "ক্ষ"},
          {"kkh/", "কখ"},
          {"k;kh", "কখ"},
          {"kqqnf", "ক্ণ"},
          {"kr", "ক্র"},
          {"kz", "ক্য"},
          {"rrk", "র্ক"},
          {"rz", "র‍্য"},
          {"desh", "দেশ"},
          {"12345", "১২৩৪৫"},
          {"t/", "ৎ"},
          {".", "।"},
          {" ", " "},
          {"aami", "আআমি"},
          {"bhalobasha", "বহালবাশা"},
          {"shikkha", "শিক্ষা"},
          {"kShoma", "কSহমা"},
          {"jibon", "জিবন"},
          {"protibad", "প্রতিবাদ"},
          {"inputmethod", "ইনপুত্মেথদ"},
          {"keyboard", "কেয়বআরদ"},
          {"keyboard-layout", "কেয়বআরদ-লায়উত"},
          {"ra/ka", "রাঁকা"},
          {"khipro", "খিপ্র"},
      },
  };
  for (const auto &[input, expected] : kCorpus) {
    EXPECT_EQ(converter.Convert(input), std::string(expected));
  }
}
