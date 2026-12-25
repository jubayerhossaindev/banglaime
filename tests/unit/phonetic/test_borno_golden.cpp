// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Golden regression test for the Borno phonetic converter: every 1-3
// character input over the typing alphabet is pinned by digest (see
// tests/golden_digest.h). Autocorrect is off; only transliteration is
// covered here. Explicit word and conjunct pairs live in
// test_borno_phonetic.cpp.

#include "BornoPhonetic.h"
#include "golden_digest.h"
#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

// One digest per leading character of kAlphabet, in alphabet order.
constexpr std::string_view kAlphabet =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,;:!?'-()";
constexpr std::array<std::uint64_t, 72> kExpectedDigests = {
    {
        0xe312b7878125516dULL, 0x5647f8ec49900198ULL, 0x0caf5f910b4d3d27ULL, 0xc055247c30684e96ULL,
        0x41bae79b0045550cULL, 0x3ff8d7e68e3031d9ULL, 0x036a68bc11421321ULL, 0x1b7cf17969caea74ULL,
        0x7a8ab6bf2c278660ULL, 0x1f6e605e69480e22ULL, 0x2bb35657ee04e663ULL, 0x2bd58b74059f1796ULL,
        0x1bfa07d035ee3688ULL, 0x0b8ac27e931cb021ULL, 0x820a049bb6f6f4bcULL, 0x6333aaa92b59a02eULL,
        0xb92465e065e9590aULL, 0x568cb4eb73dee4c4ULL, 0xc91b6e3a7dd1493bULL, 0x2a8b4f214cc57709ULL,
        0x4745485b8478731aULL, 0x1cef3fa655c15547ULL, 0xfcf6f45883a4d61cULL, 0xfb562007db89cf34ULL,
        0x33c180623ea17304ULL, 0xe76f37e7b343d7f5ULL, 0x298f873241feb24dULL, 0x2304bf7b4e98ffb8ULL,
        0x5b1e388a983b9cc7ULL, 0x898c584dfacc7451ULL, 0x2c4c4497e7609e2cULL, 0x5d4e0f9a02826539ULL,
        0x4d6a2216d84ad6c1ULL, 0xdfefe6651f028cc5ULL, 0x5c0136375375d4d3ULL, 0xcd54fc56441e7e48ULL,
        0xd7e9ffe80df68c83ULL, 0xefde7fc060df1576ULL, 0xb024ebd37a387d28ULL, 0xaabddc719afd6793ULL,
        0x45a5e623437ad048ULL, 0x5495a5cd3cd93fceULL, 0x0f1ca551b9b1d5aaULL, 0x8abe8be588538169ULL,
        0xfee8a8e6be601138ULL, 0xca0b2f6de2ba45a6ULL, 0x9efdd1d1e63e53f5ULL, 0x3503c8da23f78127ULL,
        0xe8cc558b6bd5937cULL, 0x9fa9b6bb98e69b95ULL, 0xcb5a77c493bc7395ULL, 0x99d6161c992f32f8ULL,
        0xdbae7c92bac9789bULL, 0x130a6494f2d84a7bULL, 0x54fa1ea89480cfd3ULL, 0x068c285de7c8cb63ULL,
        0xfdc5e5dfcb493df3ULL, 0xd8985b19924d0b63ULL, 0x553ea4b0d070ee0bULL, 0xd889379922cb504bULL,
        0x5509148841d5773bULL, 0xa1bd19d41bc4cf9bULL, 0xa9170db6e4634086ULL, 0x858603aa102c3b80ULL,
        0x194e313cffd30e68ULL, 0x234cc0b822ecb878ULL, 0x4e8635e83502fad0ULL, 0x2e2d922d12cf6308ULL,
        0x30cbcbde3379b658ULL, 0xbe3cae712354c1f0ULL, 0x2d0082c802ecbdd8ULL, 0xc7eba68f4af52840ULL,
    },
};

} // namespace

SUBORNO_TEST(BornoPhonetic, GoldenKeySpace) {
  const std::size_t compared = suborno::test::ExpectGoldenKeySpace3(
      kAlphabet,
      [](const std::string &input) { return suborno::engine::BornoPhonetic::Convert(input); },
      kExpectedDigests.data(), "borno");
  // 72 + 72^2 + 72^3: the full 1-3 character key space.
  EXPECT_EQ(compared, std::size_t{378504});
}
