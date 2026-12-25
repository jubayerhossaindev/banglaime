// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Golden regression test for the Avro-style phonetic converter: every
// 1-3 character input over the typing alphabet is pinned by digest
// (see tests/golden_digest.h), and common words are pinned as explicit
// input/output pairs. Autocorrect is off; only transliteration is
// covered here. Decimal inputs such as "0.8" are part of the key space
// and keep their corrected Bengali-digit output.

#include "AvroPhonetic.h"
#include "golden_digest.h"
#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace {

// One digest per leading character of kAlphabet, in alphabet order.
constexpr std::string_view kAlphabet =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,?!-` ";
constexpr std::array<std::uint64_t, 69> kExpectedDigests = {
    0x8d205d8817bb148fULL, 0xfcf2c4ffd0289e03ULL, 0xd07e31feccf16c22ULL, 0x3aed146272f761b3ULL,
    0xb7ba8b3f69c3763cULL, 0x0ff3fed2e8d0861cULL, 0x97b18291850bc11fULL, 0x3c31493bcd0ab4baULL,
    0x36fa929270efdeb8ULL, 0x60436bd9a494b53dULL, 0x6c84c255de52157dULL, 0x1b5ea2d84ad899a7ULL,
    0xbd3aa681d25dfb93ULL, 0xb9fc217f0a32a08eULL, 0x59506e907ca64dc8ULL, 0x7f94680fd2702052ULL,
    0x26b827208af19f13ULL, 0xbded3fa6dfe38821ULL, 0x63a05126721582afULL, 0x47cb34e741375363ULL,
    0xc855ce5d10e90cd6ULL, 0x35be81af0b8d43daULL, 0x3006a70e741c7edbULL, 0xffe100b1dfe8086fULL,
    0x3111e70de7922d61ULL, 0xcb8f5ba4a0539db4ULL, 0x1c979d5748e2057dULL, 0x98e646e6ca0cdb63ULL,
    0xd814fb93d3d57502ULL, 0x8bb39d654081c1d6ULL, 0x80b1cdd18fe2c3dcULL, 0xf02cc23ba685c0bcULL,
    0xf70581eb332e22bfULL, 0x52e51b05256078daULL, 0x943ef7a04b9986ebULL, 0xc9725ba8a62be97bULL,
    0x9b64e933d066aa5dULL, 0xb56bd5b9407b13c7ULL, 0x3702ee4f6dc41a33ULL, 0xf9929f26e192c438ULL,
    0x172d5ddddac33086ULL, 0x7b743ae91f164b72ULL, 0xdda91b873f297833ULL, 0x7cbf120f8955e08aULL,
    0xf1cb062087a3cb4bULL, 0x901266ed62c54448ULL, 0x211cf06fcf5a3409ULL, 0x6396aaf65d047abaULL,
    0xbe79fd344d25123bULL, 0x7d36983c188f080fULL, 0x649aae80cf476552ULL, 0x3a5b46dea3e97db4ULL,
    0x4eb110271ca99a4bULL, 0xb753fa458225cc71ULL, 0xf1c095c277953cc3ULL, 0x9582ce316c32cc4dULL,
    0x01f02dcb208fb07bULL, 0xed1f7bd643ec0be1ULL, 0x1ecd27b76043ce73ULL, 0x29241f02c7e31355ULL,
    0x22e2f682a9a28f4bULL, 0x389075b348b1fd01ULL, 0x09a93c334b7ff535ULL, 0xdd6badea12b8cd6aULL,
    0x2bdbb2dc3198e35eULL, 0x8270d05bf9a96b8eULL, 0x493a44979f8f414eULL, 0xf3f1d4e83098fbaeULL,
    0xdda764e50fa3e0f4ULL,
};

} // namespace

SUBORNO_TEST(AvroPhonetic, GoldenKeySpace) {
  const std::size_t compared = suborno::test::ExpectGoldenKeySpace3(
      kAlphabet,
      [](const std::string &input) {
        return suborno::engine::AvroPhonetic::Convert(input, nullptr, false);
      },
      kExpectedDigests.data(), "avro");
  // 69 + 69^2 + 69^3: the full 1-3 character key space, no exclusions.
  EXPECT_EQ(compared, std::size_t{333339});
}

SUBORNO_TEST(AvroPhonetic, GoldenCommonBanglaWordsAndNumbers) {
  constexpr std::array<std::pair<std::string_view, std::string_view>, 32> kCorpus = {
      {
          {"ami", "আমি"},
          {"tumi", "তুমি"},
          {"bangla", "বাংলা"},
          {"amar", "আমার"},
          {"sOnar", "সোনার"},
          {"shadhinota", "শাধিনতা"},
          {"brriShTi", "বৃষ্টি"},
          {"kShoma", "ক্ষমা"},
          {"jibon", "জিবন"},
          {"shikkha", "শিক্ষা"},
          {"bhalobasha", "ভালবাশা"},
          {"Dhaka", "ঢাকা"},
          {"Bangladesh", "বাংলাদেশ"},
          {"kothay", "কথায়"},
          {"shobdo", "শব্দ"},
          {"protibad", "প্রতিবাদ"},
          {"0123456789", "০১২৩৪৫৬৭৮৯"},
          {"123456", "১২৩৪৫৬"},
          {"2026", "২০২৬"},
          {"3.14", "৩.১৪"},
          {"12.34", "১২.৩৪"},
          {"hello-world", "হেল্ল-ওয়রলদ"},
          {"foo_bar", "ফু_বার"},
          {"AmiBanglayGaanGai", "আমিবাংলায়গাআনগাই"},
          {"programming", "প্রগ্রাম্মিং"},
          {"SubornoIME", "শুবরনঈমে"},
          {"Zakat", "্যাকাত"},
          {"Allah", "আল্লাহ"},
          {"shubho", "শুভ"},
          {"projukti", "প্রজুক্তি"},
          {"keyboard", "কেয়বয়ারদ"},
          {"input-method", "ইনপুত-মেথদ"},
      },
  };
  for (const auto &[input, expected] : kCorpus) {
    EXPECT_EQ(suborno::engine::AvroPhonetic::Convert(input, nullptr, false), std::string(expected));
  }
}
