// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Golden regression test for the National and Probhat fixed layouts:
// every 1-2 character input over the typing alphabet, in both Normal
// and Traditional typing styles, is pinned by digest (see
// tests/golden_digest.h). The digests pin the exact UTF-8 output bytes,
// including which composite-vowel form each layout emits. Conjunct and
// reph orderings are additionally pinned as explicit pairs below.

#include "FixedLayouts.h"
#include "Types.h"
#include "golden_digest.h"
#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace {

// One digest per leading character of kAlphabet, in alphabet order,
// for each layout/style combination.
constexpr std::string_view kAlphabet =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
    "`~!@#$%^&*()-_=+[]{}\\|;:'\",.<>/? ";
constexpr std::array<std::uint64_t, 95> kNationalNormalDigests = {
    {
        0x5bb0c92ff2106ceeULL, 0x1b326b323c443608ULL, 0xbc48132858771b3aULL, 0x67af109a211a8bf0ULL,
        0x712809932cda916aULL, 0x84b4b62d14cb9992ULL, 0x24d95b171848a55dULL, 0x6cc2cbf8fe7b55f0ULL,
        0x53bc65f3bb631d32ULL, 0x7e884e4e07d17622ULL, 0x7994d3acf9e342b8ULL, 0xd6ce9e4c7e5750b8ULL,
        0x7b793c1612e76dc4ULL, 0x0b96a2d0125eba88ULL, 0xa97aeac0caa136eeULL, 0x5bc4723157060082ULL,
        0x27000b71dd389652ULL, 0x533209be546aa310ULL, 0x3fe506aadc4f82f2ULL, 0x168856a2058fe2f2ULL,
        0xab2ab9cf6bcc3b40ULL, 0x11173e1c135d6fc5ULL, 0xb53ec320aa55d7beULL, 0xf80a813803fcd016ULL,
        0xca0f67f126124f04ULL, 0x2312d49cc9dcd4d4ULL, 0x64ad55b5751fb058ULL, 0x2c8d67a722248ebeULL,
        0x9a6bf80efc2e8c78ULL, 0x230b5f1040b83254ULL, 0x67e811bd247f2444ULL, 0x5ffb5a361ba4fce3ULL,
        0x8cab020d913f29e6ULL, 0x04b8501806eca21eULL, 0x4a8d0f799b2c0504ULL, 0x4e72ce54d3dd58a0ULL,
        0x1dc424224bac9bdeULL, 0xdb5ae5ab5d725f62ULL, 0x20dbc92f93d9f6e4ULL, 0x7666c561c904e9feULL,
        0xec7165bdfdcfae60ULL, 0x28c90a03a995c0e4ULL, 0x54e857d58cf17410ULL, 0xc1b1add0289f268eULL,
        0x806952f4d8f37c1cULL, 0x4ad818cb149ba648ULL, 0x0aa1ad521b3a115aULL, 0x5523dff5e3633488ULL,
        0x844f295cbeec3410ULL, 0x867e10799dac2ab8ULL, 0x979f3c5e8a025b42ULL, 0x4674cb22ee15cfd2ULL,
        0x898c795ed589a4eaULL, 0xa41af6e56507eb34ULL, 0x356214f31676368eULL, 0x63f4eb9e967eb44cULL,
        0x46a4aef2c129a47aULL, 0x5f71daef90beb414ULL, 0x47d8bfd83e2bc046ULL, 0x355e56d39976306cULL,
        0x8162e06d3e628dcaULL, 0x886568a6e960e0e4ULL, 0xb3e4ead6c577810cULL, 0x3e13b647a29e1250ULL,
        0x00c50e4fc0c2c206ULL, 0x0c3c655d871973ccULL, 0x8e56ff3c721a0186ULL, 0x03417ee84390e118ULL,
        0x071ba4ed5677f30eULL, 0x5e08dfa2bbb837e0ULL, 0x1c055eb98fa1d85cULL, 0xb58c0173fd0cbeb8ULL,
        0xf72496fc8b9a6d5cULL, 0xe4179403d9bdca26ULL, 0xcbacc8b3cb7a3d7eULL, 0xcf2842e32bda27beULL,
        0x07713493f1c2831eULL, 0x84f0da70e4182ee6ULL, 0x5762f3dbd1135de6ULL, 0xa788ba7a08920e9eULL,
        0xa7c0ab29b74ab4a6ULL, 0x1c8107d90c9f961eULL, 0x13c045953b5d299aULL, 0xf8a1d8748c6697feULL,
        0x3bbb224778b92226ULL, 0xa0640ae2071511d8ULL, 0xb837b016779de1eeULL, 0xbb6a8ca3aef5989cULL,
        0xbb60e7c533729f7cULL, 0x0a9cd53318761460ULL, 0x30ef43300d4d34bcULL, 0xb3d88a5333ef8820ULL,
        0x6b3e4d424540b9beULL, 0x00edd393973599beULL, 0x03d0dd749d9f6e8cULL,
    },
};
constexpr std::array<std::uint64_t, 95> kNationalTraditionalDigests = {
    {
        0x5bb0c92ff2106ceeULL, 0x1b326b323c443608ULL, 0xd2d5a752ab1e68b6ULL, 0xc02f43a8ecc761d4ULL,
        0x712809932cda916aULL, 0x84b4b62d14cb9992ULL, 0x24d95b171848a55dULL, 0x6cc2cbf8fe7b55f0ULL,
        0x53bc65f3bb631d32ULL, 0x7e884e4e07d17622ULL, 0x7994d3acf9e342b8ULL, 0xd6ce9e4c7e5750b8ULL,
        0x7b793c1612e76dc4ULL, 0x0b96a2d0125eba88ULL, 0xa97aeac0caa136eeULL, 0x5bc4723157060082ULL,
        0x27000b71dd389652ULL, 0x533209be546aa310ULL, 0x3fe506aadc4f82f2ULL, 0x168856a2058fe2f2ULL,
        0xab2ab9cf6bcc3b40ULL, 0x11173e1c135d6fc5ULL, 0xb53ec320aa55d7beULL, 0xf80a813803fcd016ULL,
        0xca0f67f126124f04ULL, 0x2312d49cc9dcd4d4ULL, 0x64ad55b5751fb058ULL, 0x2c8d67a722248ebeULL,
        0xc8630cfc63577950ULL, 0x230b5f1040b83254ULL, 0x67e811bd247f2444ULL, 0x5ffb5a361ba4fce3ULL,
        0x8cab020d913f29e6ULL, 0x04b8501806eca21eULL, 0x4a8d0f799b2c0504ULL, 0x4e72ce54d3dd58a0ULL,
        0x1dc424224bac9bdeULL, 0xdb5ae5ab5d725f62ULL, 0x20dbc92f93d9f6e4ULL, 0x7666c561c904e9feULL,
        0xec7165bdfdcfae60ULL, 0x28c90a03a995c0e4ULL, 0x54e857d58cf17410ULL, 0xc1b1add0289f268eULL,
        0x806952f4d8f37c1cULL, 0x4ad818cb149ba648ULL, 0x0aa1ad521b3a115aULL, 0x5523dff5e3633488ULL,
        0x844f295cbeec3410ULL, 0x867e10799dac2ab8ULL, 0x979f3c5e8a025b42ULL, 0x4674cb22ee15cfd2ULL,
        0x898c795ed589a4eaULL, 0xa41af6e56507eb34ULL, 0x356214f31676368eULL, 0x63f4eb9e967eb44cULL,
        0x46a4aef2c129a47aULL, 0x5f71daef90beb414ULL, 0x47d8bfd83e2bc046ULL, 0x355e56d39976306cULL,
        0x8162e06d3e628dcaULL, 0x886568a6e960e0e4ULL, 0xb3e4ead6c577810cULL, 0x3e13b647a29e1250ULL,
        0x00c50e4fc0c2c206ULL, 0x0c3c655d871973ccULL, 0x8e56ff3c721a0186ULL, 0x03417ee84390e118ULL,
        0x071ba4ed5677f30eULL, 0x5e08dfa2bbb837e0ULL, 0x1c055eb98fa1d85cULL, 0xb58c0173fd0cbeb8ULL,
        0xf72496fc8b9a6d5cULL, 0xe4179403d9bdca26ULL, 0xcbacc8b3cb7a3d7eULL, 0xcf2842e32bda27beULL,
        0x07713493f1c2831eULL, 0x84f0da70e4182ee6ULL, 0x5762f3dbd1135de6ULL, 0xa788ba7a08920e9eULL,
        0xa7c0ab29b74ab4a6ULL, 0x1c8107d90c9f961eULL, 0x13c045953b5d299aULL, 0xf8a1d8748c6697feULL,
        0x3bbb224778b92226ULL, 0xa0640ae2071511d8ULL, 0xb837b016779de1eeULL, 0xbb6a8ca3aef5989cULL,
        0xbb60e7c533729f7cULL, 0x0a9cd53318761460ULL, 0x30ef43300d4d34bcULL, 0xb3d88a5333ef8820ULL,
        0x6b3e4d424540b9beULL, 0x00edd393973599beULL, 0x03d0dd749d9f6e8cULL,
    },
};
constexpr std::array<std::uint64_t, 95> kProbhatNormalDigests = {
    {
        0xb1ac8fe1d79f1a83ULL, 0xa23b252b85485385ULL, 0x454c33ff05e1ed4fULL, 0xdbbb80b25b954e15ULL,
        0x60f5fbda574ba833ULL, 0xb7b418f8d771392dULL, 0x658d0ba9f03f845bULL, 0x3946ad92de57e4ddULL,
        0xbfaf94195611ba4bULL, 0xbd6ad749e3842a75ULL, 0x88da824111eb596fULL, 0xbf67a0157fda8a89ULL,
        0x13cb225c21065a4fULL, 0xb8ac25a7aeb4decdULL, 0xe23d0b0144e80a17ULL, 0x3a8e1849939460e9ULL,
        0x42ff91a01b841277ULL, 0xfdc668bbf7aec1c5ULL, 0x7235786614e3f0afULL, 0xf142dd45f1676441ULL,
        0x029ab35e38f63f1bULL, 0xdaf4fe30e04351b5ULL, 0xaf209bab4367ce77ULL, 0xe7306297864801fdULL,
        0x87a6080e5535a18bULL, 0xcf5f0c03476d1fc1ULL, 0x100c45da22e3ee52ULL, 0xd408697e29e9c20dULL,
        0x9ed9c8b996a885a7ULL, 0x21fecd1194c3c41dULL, 0xba7817f9b2bf2453ULL, 0x9746753a14dd7611ULL,
        0x95edc049357f4ba7ULL, 0xeb84e46e754ad9adULL, 0x3d023b3103af47dbULL, 0x63ba19a776e8d2bdULL,
        0x8f25b7cc9dae6ae3ULL, 0x003c18f945f79705ULL, 0xa2beebd16dc1906bULL, 0xfb0f3b8ba0bf1809ULL,
        0x8d8bcdf62af3a197ULL, 0x49791068fad74fd1ULL, 0x477fc3f180778d57ULL, 0x4a8c010236135eedULL,
        0x121e2f5ffde53e77ULL, 0x810245447a9740b5ULL, 0x4fec549232657713ULL, 0x915908173491619dULL,
        0x2f0c642904f6c4a7ULL, 0x5a2d0fca40a989d5ULL, 0xee7706cc58058dc3ULL, 0x5a822c10d2ec7371ULL,
        0x8aa3569bdeb9935dULL, 0xf52c9acb986c3643ULL, 0x52c94cbbe7549cddULL, 0x93ce48730bb9f5c7ULL,
        0x851ba3d7834f525dULL, 0x1e8fe2011c53dd33ULL, 0xf48da5ecd3c8c25dULL, 0xcdbe1bbb67744bffULL,
        0x99b83afed7ea632dULL, 0x4b581a9d2ef553c3ULL, 0x5671bad10dc82309ULL, 0x576b21ecc1835019ULL,
        0x8ea828df007dee77ULL, 0x42983c61f4e05d49ULL, 0xe29de048e4783183ULL, 0xfaab0231214355cdULL,
        0xa00a84d720845b47ULL, 0xa6c20444447a4811ULL, 0xd7769f99e56df875ULL, 0x1920d00581fa2581ULL,
        0x50aa7067aeff67b9ULL, 0x36efa2b295ad9a87ULL, 0xd8bcd055aba55ed7ULL, 0x6976ad794ecad00bULL,
        0x72f8225c0ee92ed7ULL, 0xbbbac37fe9340e53ULL, 0xd5e2371e8d4b3ce7ULL, 0x8e7693844a311803ULL,
        0x307b79132cc01fc7ULL, 0x07937ee051eb01dbULL, 0x0751764825683a39ULL, 0x2a50bd8c6ea0bd23ULL,
        0x11e3a4c80061e333ULL, 0x023dc704cabef381ULL, 0x213c181df48d41cbULL, 0x44d6d1369c982ea9ULL,
        0x32861191c09714b9ULL, 0xa6441e6750104511ULL, 0xef357f3a06362ab9ULL, 0xcb2b9c5ee3462f51ULL,
        0x12dfadca3735d1b4ULL, 0x1183bdfdc731fc8bULL, 0xe3b16f04bf27c209ULL,
    },
};
constexpr std::array<std::uint64_t, 95> kProbhatTraditionalDigests = {
    {
        0xb1ac8fe1d79f1a83ULL, 0xa23b252b85485385ULL, 0x454c33ff05e1ed4fULL, 0xdbbb80b25b954e15ULL,
        0x60f5fbda574ba833ULL, 0xb7b418f8d771392dULL, 0x658d0ba9f03f845bULL, 0x3946ad92de57e4ddULL,
        0xea2350d581ee8903ULL, 0xbd6ad749e3842a75ULL, 0x88da824111eb596fULL, 0xbf67a0157fda8a89ULL,
        0x13cb225c21065a4fULL, 0xb8ac25a7aeb4decdULL, 0xe23d0b0144e80a17ULL, 0x3a8e1849939460e9ULL,
        0x42ff91a01b841277ULL, 0xfdc668bbf7aec1c5ULL, 0x7235786614e3f0afULL, 0xf142dd45f1676441ULL,
        0x029ab35e38f63f1bULL, 0xdaf4fe30e04351b5ULL, 0xaf209bab4367ce77ULL, 0xe7306297864801fdULL,
        0x87a6080e5535a18bULL, 0xcf5f0c03476d1fc1ULL, 0x100c45da22e3ee52ULL, 0xd408697e29e9c20dULL,
        0x9ed9c8b996a885a7ULL, 0x21fecd1194c3c41dULL, 0xba7817f9b2bf2453ULL, 0x9746753a14dd7611ULL,
        0x95edc049357f4ba7ULL, 0xeb84e46e754ad9adULL, 0x3d023b3103af47dbULL, 0x63ba19a776e8d2bdULL,
        0x8f25b7cc9dae6ae3ULL, 0x003c18f945f79705ULL, 0xa2beebd16dc1906bULL, 0xfb0f3b8ba0bf1809ULL,
        0x8d8bcdf62af3a197ULL, 0x49791068fad74fd1ULL, 0x477fc3f180778d57ULL, 0x4a8c010236135eedULL,
        0x121e2f5ffde53e77ULL, 0x810245447a9740b5ULL, 0x4fec549232657713ULL, 0x915908173491619dULL,
        0x2f0c642904f6c4a7ULL, 0x5a2d0fca40a989d5ULL, 0xee7706cc58058dc3ULL, 0x5a822c10d2ec7371ULL,
        0x8aa3569bdeb9935dULL, 0xf52c9acb986c3643ULL, 0x52c94cbbe7549cddULL, 0x93ce48730bb9f5c7ULL,
        0x851ba3d7834f525dULL, 0x1e8fe2011c53dd33ULL, 0xf48da5ecd3c8c25dULL, 0xcdbe1bbb67744bffULL,
        0x99b83afed7ea632dULL, 0x4b581a9d2ef553c3ULL, 0x5671bad10dc82309ULL, 0x576b21ecc1835019ULL,
        0x8ea828df007dee77ULL, 0x42983c61f4e05d49ULL, 0xe29de048e4783183ULL, 0xfaab0231214355cdULL,
        0xa00a84d720845b47ULL, 0xa6c20444447a4811ULL, 0xd7769f99e56df875ULL, 0x1920d00581fa2581ULL,
        0x50aa7067aeff67b9ULL, 0x36efa2b295ad9a87ULL, 0xd8bcd055aba55ed7ULL, 0x6976ad794ecad00bULL,
        0x72f8225c0ee92ed7ULL, 0xbbbac37fe9340e53ULL, 0x748fc2a8ca404497ULL, 0x8e7693844a311803ULL,
        0x326fd51107a7eb87ULL, 0x07937ee051eb01dbULL, 0x0751764825683a39ULL, 0x2a50bd8c6ea0bd23ULL,
        0x11e3a4c80061e333ULL, 0x023dc704cabef381ULL, 0x213c181df48d41cbULL, 0x44d6d1369c982ea9ULL,
        0x32861191c09714b9ULL, 0xa6441e6750104511ULL, 0xef357f3a06362ab9ULL, 0xcb2b9c5ee3462f51ULL,
        0x12dfadca3735d1b4ULL, 0x1183bdfdc731fc8bULL, 0xe3b16f04bf27c209ULL,
    },
};

using suborno::engine::FixedLayouts;
using suborno::engine::TypingStyle;

void ExpectCorpus(bool national, TypingStyle style,
                  const std::pair<std::string_view, std::string_view> *corpus, std::size_t size) {
  for (std::size_t index = 0; index < size; ++index) {
    const auto &[input, expected] = corpus[index];
    const std::string actual = national ? FixedLayouts::ConvertNational(input, style)
                                        : FixedLayouts::ConvertProbhat(input, style);
    EXPECT_EQ(actual, std::string(expected));
  }
}

} // namespace

SUBORNO_TEST(FixedLayouts, RephWithoutConsonantClusterPreservesOrder) {
  EXPECT_EQ(FixedLayouts::ConvertNational("aA", TypingStyle::Normal), "ৃর্");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("a|", TypingStyle::Normal), "ার্");
}

SUBORNO_TEST(FixedLayouts, CompositeKarAndProbhatRephOrder) {
  EXPECT_EQ(FixedLayouts::ConvertNational("cf", TypingStyle::Normal), "ো");
  EXPECT_EQ(FixedLayouts::ConvertNational("kcf", TypingStyle::Normal), "তো");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("c|", TypingStyle::Normal), "চর্");
  EXPECT_EQ(FixedLayouts::ConvertProbhat("q|", TypingStyle::Normal), "র্দ");
}

SUBORNO_TEST(FixedLayouts, NationalGoldenKeySpace) {
  const std::size_t normal = suborno::test::ExpectGoldenKeySpace2(
      kAlphabet,
      [](const std::string &input) {
        return FixedLayouts::ConvertNational(input, TypingStyle::Normal);
      },
      kNationalNormalDigests.data(), "national-normal");
  const std::size_t traditional = suborno::test::ExpectGoldenKeySpace2(
      kAlphabet,
      [](const std::string &input) {
        return FixedLayouts::ConvertNational(input, TypingStyle::Traditional);
      },
      kNationalTraditionalDigests.data(), "national-traditional");
  // 95 + 95^2 inputs per style.
  EXPECT_EQ(normal, std::size_t{9120});
  EXPECT_EQ(traditional, std::size_t{9120});

  constexpr std::array<std::pair<std::string_view, std::string_view>, 16> kNormalCorpus = {
      {
          {"ckgvf", "েত্রা"},
          {"ckgvX", "েত্রৗ"},
          {"cjf", "েকা"},
          {"cjX", "েকৗ"},
          {"dj", "িক"},
          {"jz", "ক্র"},
          {"jdz", "ক্রি"},
          {"jmA", "কর্ম"},
          {"jzcf", "ক্রো"},
          {"hfQVf", "বাংলা"},
          {"vZ", "র‍্য"},
          {"g1", "্১"},
          {"g$", "্৳"},
          {"g(", "ৢ"},
          {"g9", "্৯"},
          {"gG", "॥"},
      },
  };
  constexpr std::array<std::pair<std::string_view, std::string_view>, 16> kTraditionalCorpus = {
      {
          {"ckgvf", "ত্রো"},
          {"ckgvX", "ত্রৌ"},
          {"cjf", "কো"},
          {"cjX", "কৌ"},
          {"dj", "কি"},
          {"jz", "ক্র"},
          {"jdz", "ক্রি"},
          {"jmA", "কর্ম"},
          {"jzcf", "ক্রো"},
          {"hfQVf", "বাংলা"},
          {"vZ", "র‍্য"},
          {"g1", "্১"},
          {"g$", "্৳"},
          {"g(", "ৢ"},
          {"g9", "্৯"},
          {"gG", "॥"},
      },
  };
  ExpectCorpus(true, TypingStyle::Normal, kNormalCorpus.data(), kNormalCorpus.size());
  ExpectCorpus(true, TypingStyle::Traditional, kTraditionalCorpus.data(),
               kTraditionalCorpus.size());
}

SUBORNO_TEST(FixedLayouts, ProbhatGoldenKeySpace) {
  const std::size_t normal = suborno::test::ExpectGoldenKeySpace2(
      kAlphabet,
      [](const std::string &input) {
        return FixedLayouts::ConvertProbhat(input, TypingStyle::Normal);
      },
      kProbhatNormalDigests.data(), "probhat-normal");
  const std::size_t traditional = suborno::test::ExpectGoldenKeySpace2(
      kAlphabet,
      [](const std::string &input) {
        return FixedLayouts::ConvertProbhat(input, TypingStyle::Traditional);
      },
      kProbhatTraditionalDigests.data(), "probhat-traditional");
  // 95 + 95^2 inputs per style.
  EXPECT_EQ(normal, std::size_t{9120});
  EXPECT_EQ(traditional, std::size_t{9120});

  constexpr std::array<std::pair<std::string_view, std::string_view>, 16> kNormalCorpus = {
      {
          {"baLla", "বাংলা"},
          {"baMla", "বাঙলা"},
          {"ik", "িক"},
          {"[k", "েক"},
          {"k[a", "কো"},
          {"Aa", "আ"},
          {"/a", "আ"},
          {"/}", "ঔ"},
          {"/[", "এ"},
          {"/{", "ঐ"},
          {"k{", "কৈ"},
          {"k[a", "কো"},
          {"k}a", "কৌা"},
          {"k|", "র্ক"},
          {"k/r", "ক্র"},
          {"k/y", "ক্এ"},
      },
  };
  constexpr std::array<std::pair<std::string_view, std::string_view>, 16> kTraditionalCorpus = {
      {
          {"baLla", "বাংলা"},
          {"baMla", "বাঙলা"},
          {"ik", "কি"},
          {"[k", "কে"},
          {"k[a", "কো"},
          {"Aa", "আ"},
          {"/a", "আ"},
          {"/}", "ঔ"},
          {"/[", "এ"},
          {"/{", "ঐ"},
          {"k{", "কৈ"},
          {"k[a", "কো"},
          {"k}a", "কৌা"},
          {"k|", "র্ক"},
          {"k/r", "ক্র"},
          {"k/y", "ক্এ"},
      },
  };
  ExpectCorpus(false, TypingStyle::Normal, kNormalCorpus.data(), kNormalCorpus.size());
  ExpectCorpus(false, TypingStyle::Traditional, kTraditionalCorpus.data(),
               kTraditionalCorpus.size());
}
