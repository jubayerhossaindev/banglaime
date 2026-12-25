// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// Golden key-space regression for the production Khipro engine.
//
// This replaces the former differential test against the test-only upstream
// MIM parser (tests/upstream_reference/khipro/mim_engine.{cpp,h}, removed).
// Coverage is unchanged: the same exhaustive one-, two- and three-key space
// over the same 69-key alphabet (69 + 69^2 + 69^3 = 333,339 inputs) plus the
// same 27 curated corpus inputs, 333,366 conversions in total. Instead of a
// second parser, every conversion is pinned by SHA-256 digests of the
// serialized input/output stream: one digest per first key (so a failure
// names the affected key) and one digest over the whole stream including
// the corpus. The curated corpus is also asserted verbatim below.
//
// Provenance of the pinned values: generated from the production engine at
// base commit 7346d53, where the differential test against the upstream
// parser passed with zero mismatches over this exact key space, so the
// digests pin behavior that was verified against the oracle before its
// removal. Any future behavior change -- intended or not -- must update
// these digests deliberately in the same commit, with the corpus table
// showing the human-readable effect for common inputs.
//
// Serialization (must match the generator): for each input in iteration
// order, feed input bytes, one NUL byte, output bytes, one 0xFF byte.

#include "KhiproEngine.h"
#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace {

class Sha256 {
public:
  Sha256() {
    Reset();
  }
  void Reset() {
    state_ = {
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
    };
    buffer_.fill(0);
    bufferSize_ = 0;
    totalSize_ = 0;
  }
  void Update(std::string_view data) {
    totalSize_ += data.size();
    for (const char ch : data) {
      buffer_[bufferSize_++] = static_cast<uint8_t>(ch);
      if (bufferSize_ == buffer_.size()) {
        Compress(buffer_.data());
        bufferSize_ = 0;
      }
    }
  }
  std::string HexDigest() {
    const uint64_t bitLength = totalSize_ * 8U;
    UpdateByte(0x80U);
    while (bufferSize_ != 56U) {
      UpdateByte(0U);
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
      UpdateByte(static_cast<uint8_t>(bitLength >> static_cast<uint64_t>(shift)));
    }
    static constexpr std::string_view kHex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (const uint32_t word : state_) {
      for (int shift = 28; shift >= 0; shift -= 4) {
        out.push_back(kHex[(word >> static_cast<uint32_t>(shift)) & 0xFU]);
      }
    }
    return out;
  }

private:
  void UpdateByte(uint8_t byte) {
    buffer_[bufferSize_++] = byte;
    if (bufferSize_ == buffer_.size()) {
      Compress(buffer_.data());
      bufferSize_ = 0;
    }
  }
  static uint32_t RotateRight(uint32_t value, uint32_t bits) {
    return (value >> bits) | (value << (32U - bits));
  }
  void Compress(const uint8_t *block) {
    static constexpr std::array<uint32_t, 64> kRoundConstants = {
        0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
        0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
        0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
        0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
        0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
        0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
        0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
        0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
        0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
        0xc67178f2U,
    };
    std::array<uint32_t, 64> words{};
    for (size_t i = 0; i < 16; ++i) {
      words[i] = (static_cast<uint32_t>(block[i * 4]) << 24U) |
                 (static_cast<uint32_t>(block[(i * 4) + 1]) << 16U) |
                 (static_cast<uint32_t>(block[(i * 4) + 2]) << 8U) |
                 static_cast<uint32_t>(block[(i * 4) + 3]);
    }
    for (size_t i = 16; i < words.size(); ++i) {
      const uint32_t s0 =
          RotateRight(words[i - 15], 7) ^ RotateRight(words[i - 15], 18) ^ (words[i - 15] >> 3U);
      const uint32_t s1 =
          RotateRight(words[i - 2], 17) ^ RotateRight(words[i - 2], 19) ^ (words[i - 2] >> 10U);
      words[i] = words[i - 16] + s0 + words[i - 7] + s1;
    }
    auto [a, b, c, d, e, f, g, h] = state_;
    for (size_t i = 0; i < words.size(); ++i) {
      const uint32_t sum1 = RotateRight(e, 6) ^ RotateRight(e, 11) ^ RotateRight(e, 25);
      const uint32_t choice = (e & f) ^ (~e & g);
      const uint32_t temp1 = h + sum1 + choice + kRoundConstants[i] + words[i];
      const uint32_t sum0 = RotateRight(a, 2) ^ RotateRight(a, 13) ^ RotateRight(a, 22);
      const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t temp2 = sum0 + majority;
      h = g;
      g = f;
      f = e;
      e = d + temp1;
      d = c;
      c = b;
      b = a;
      a = temp1 + temp2;
    }
    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
  }
  std::array<uint32_t, 8> state_{};
  std::array<uint8_t, 64> buffer_{};
  size_t bufferSize_ = 0;
  uint64_t totalSize_ = 0;
};

void FeedConversion(Sha256 &digest, const std::string &input, const std::string &output) {
  digest.Update(input);
  digest.Update(std::string_view("\0", 1));
  digest.Update(output);
  digest.Update(std::string_view("\xff", 1));
}

std::string ReadKhiproSpec() {
  std::ifstream file(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim"), std::ios::binary);
  EXPECT_TRUE(file.good());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

} // namespace

SUBORNO_TEST(Khipro, GoldenKeySpaceDigests) {
  // Known-answer check so a broken digest implementation cannot silently
  // agree with itself: SHA-256("abc") per FIPS 180-4.
  Sha256 knownAnswer;
  knownAnswer.Update("abc");
  EXPECT_EQ(knownAnswer.HexDigest(),
            std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

  const std::string spec = ReadKhiproSpec();
  suborno::engine::KhiproEngine current;
  EXPECT_TRUE(current.LoadFromSpec(spec));
  EXPECT_TRUE(current.IsLoaded());

  constexpr std::string_view alphabet =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./;[]{}";
  // One pinned digest per first key, in alphabet order. Each bucket covers
  // that key alone, every two-key input starting with it, and every
  // three-key input starting with it (1 + 69 + 69^2 = 4,831 conversions).
  constexpr std::array<std::string_view, 69> kBucketDigests = {
      "96332078a66bde2871764b61cf2eaf67d47f764bf8ce2584f225c9bc22c91cf3", // first key "a"
      "647ba69495e8b7e223e16d8929f9705e2d7e05cdcd279b16e728dac5ca6af3ce", // first key "b"
      "83e7845bd602b9496c53461312edc7371f808ffd63c2ac99ac3c2db97a41beaa", // first key "c"
      "e0c6d375c6bfa3a7c9f86b7006d5c2c41e092957c583077bf9d9fd203476f8ed", // first key "d"
      "2a9a9ae8ef0d338fa324170ca546b28d6a829bd1c0d59a843ff6f47243febbd7", // first key "e"
      "513412820bf9c8205acf90a462eb1378e2b351cece2edc409b09b19fa5722a5e", // first key "f"
      "e1a7655f12b6e2e8ac62576181796b7a53cebd54a474e75e816a347398a884f5", // first key "g"
      "42bfdbdf271005127d761f9242e24f7dd7c1f0a5e22445c25090acdbe06bed7d", // first key "h"
      "1be07dc90a3cf4337e16fb77ccda9e2e40c3d84a60c62cf14d853638fb181fae", // first key "i"
      "672581a841a4e72dadfd433cb668f7c051bf079a1936e6a892e05e43f2f53263", // first key "j"
      "cd7326ac69041b9fc4d73620cdd566b631370593a8777da5147b6ecd5e2106ad", // first key "k"
      "6543095eb6d2a3927b0fb978e49de28379c6fdbd656d14e7b46b564dd99ea000", // first key "l"
      "08dc8604dcc83cef5cd2362fd170f64947b4a232f30227bce991cd83e6d2cd02", // first key "m"
      "23b93ade2b972d550e32bf40663b6e6f69b38af00cefd6ef9623a9d6cdfae4b2", // first key "n"
      "8fbb12241a6d8bf25a0727b67460c76d02293bd404cad76d4cdc5013a546d3db", // first key "o"
      "cb11b39079f369220e357d13d58e141feac3a3051093c5998975853dbcaecf35", // first key "p"
      "320fa9c48cebc9a6f5092f4fdb0b0b7c92e4cb7f5086d74a4411e475165441b0", // first key "q"
      "fb1c48d69aee23d4678c7bb01888f5b6c42fc45c56bb409152ea74dd2baaf916", // first key "r"
      "1c4db797624ded8274e894d31f6a641a9ba9763e9274ea955060f8768a932793", // first key "s"
      "ed632737cfdec774e4175e2007866becfd07e3601d01e311badbcd2c3f9d0756", // first key "t"
      "ce272a64c3ebfb7a2c5d57f2c3b212779850a3ce582d998816e5023fa0e5206d", // first key "u"
      "2510bacaee0edc7af334761d111d11cb8b50255466acb0fe2107e8bf89fe18ce", // first key "v"
      "5eb49943c36275389d8799bc8a9cb7403a27811b0d2a60615fa9a3f9d3fa240e", // first key "w"
      "03851763a8ab7fb80ef7d7fda74b7ec8c95903055b2a5bc3ffed7f04a03f4a86", // first key "x"
      "f88a25dba733d56e8abf57298ad3f5f64d2b6982854747ca85d6481d8ffdad45", // first key "y"
      "8e407dc268ba16ed0385996f820fb6cb0f94954de44f2760a8fed888f04f836d", // first key "z"
      "15eaad05af18e6a604d4a8a7951f33938698d00301a914868023f7126b4fa92d", // first key "A"
      "0d22cfb5260013938a5fdd5d6cf60cefc365a195b07f1a656a3bbde9b13957d1", // first key "B"
      "4fd929078f8f676ce5f7cf4c4fb28952a83dca160c76a765056f0375937ccfa3", // first key "C"
      "b6be8d29e4867afd1e0f110366209b77de9f0d054090a4d892c6988f6bf41c50", // first key "D"
      "103c1b580902913c6cd5e3348bff942167de483fab5f7101dcfe21906faead6f", // first key "E"
      "13a9b515320199d9132a91ee004484323a3de70873b6279eb37ad114e495fb97", // first key "F"
      "a10b7b3cf76cdc117de3473441adda5508426126c54f0daa4416f5dddec4c80c", // first key "G"
      "40658b154de379ab4f6f3a85e4f6c16628b0d92e3b93682a74c61b8cd752f488", // first key "H"
      "967fec0ebc111827c603c14adbab8aa77e9ee354c3f11aacfdd9bc66f8579894", // first key "I"
      "f465e99b1bcdab8cabc31f1cbae38f89605dbdfc97eaf60712e6b02271d86da3", // first key "J"
      "1e864e434715c3c40495c9761192bf7dcaa8c8a35cd23c7f128c1c55ec35554a", // first key "K"
      "6cc2f7ba0b64b3c79841c269a1380b3eb6c7f10e0acfe2625f97500a60f9c1a0", // first key "L"
      "42961ec00b59b28411930fce14d78670097e2d8fdff6ba73cb6dfd6659e4a83d", // first key "M"
      "0000c44e94e2e5302d28eeae635937722e40d4c34e073b8cbe4401a0467b8bf0", // first key "N"
      "c7cdf9a6fb76a1593727549d49f997481517ffb64117f2d2368ac591974a7773", // first key "O"
      "126be39f452487aa483cd41aa2f44ba658e0e72496fff3276025111d070af59e", // first key "P"
      "75f6ee3ad323796a0e3e24fb66c080096722478283a89b26832803bc4c4bbed7", // first key "Q"
      "19dbc4ae3c5a108aa9497612703894d62cdd3ccfcde564de3fcea5e1c927ec69", // first key "R"
      "4673fcd60fcc63a4f33f93e3b07fca5e27480336d146dbc1c814062fababb22f", // first key "S"
      "5202911c5ee653e699a64637232cd9a04eb3cbda7a18601c8db1b701145c8376", // first key "T"
      "54eae4c794db01ef83551b0da454d72332b62fcce01d3e792b0cd14f656430bd", // first key "U"
      "2a0e57b7f28e207f67d45597c2e18557e4dc08aca5b41506cd458110a6a7a08c", // first key "V"
      "5440d0959c14c2095c7b90d819254b3bf23040c174de2a4684001cca61b00718", // first key "W"
      "a2fcbd1908f49393ad3e821dba991b1e3d60136fe49077f18e0f0bb49dd5a5fe", // first key "X"
      "9a5f7882a1abe6ae1eb3ce811b848d0a1b1855d47d0faa8f35b228d96f26cdc1", // first key "Y"
      "ce99d4800c23846bf44cbce90ba306835ed05470d9e9b586e3fe11bb9d890949", // first key "Z"
      "ac0a4399d80be9ecf4794e2b70955a81cdca378d97aca7d82ee97f4294e007b6", // first key "0"
      "0f148c2fa393fc3521992b2e2b89f7f07aacb32fb5123e4fdc8c4008aca5eaa0", // first key "1"
      "d57af4f326550d17f95ad4ec77d89358aefb4077b3cba7d1a7e44626817e5fa5", // first key "2"
      "abf319cde7cbee892e7d120783b631c6cfa45516f9cf39a57953bb612c5a39b9", // first key "3"
      "0f3c3721e49026033c20aa69b915d9a7b17e02a0ed457de89c79215a05fd5bff", // first key "4"
      "0eeb5268d5a063343a4754cc15106030dfc4b810a4d3f6c9242f1c3ac06eafba", // first key "5"
      "12409168a7a1f8b31eb2d9c7055cbb81595291feed14e3dd71979eafeb4e0476", // first key "6"
      "b01da6b3c5f210659fa738ef71f129d19aebfd4433659d879c382cf819e792d4", // first key "7"
      "0c917de375a3d90a6b987d55ea2d0f3ae6a2c91164672338ba8118d08d8fab1a", // first key "8"
      "aad178ac6677db0c543248dba404722751924888d417e116826e128c886f071f", // first key "9"
      "45c32ccff49bb8ed324b23403de4b6724fa4727a655a7d6ec800d36a38a67051", // first key "."
      "83f47165c4a96e509c88098d7dd0c585f7ba68c07f54d8a4a989f40b6d255f5e", // first key "/"
      "f952199b22c815860e5fd06d21186e715c9899bc4f287f9845d2571357f49c23", // first key ";"
      "0382dc475df2af8589441a8b4e050cd7fb8ea4febf583bbc0f74c5a21a986dbc", // first key "["
      "873c345ac8f049efa21285ef28bb59321609b90fa8b62642017cdb5268a6013c", // first key "]"
      "da3c022e5a8347370a84461914e7d364bb08872673fde391bca6c9d8ad7d2658", // first key "{"
      "e244033bd49601e01b65212a3bb2d5a9fb37a18f4b611a31c4984d6ed4874556", // first key "}"
  };
  static_assert(kBucketDigests.size() == alphabet.size());

  size_t compared = 0;
  uint64_t outputBytes = 0;
  Sha256 all;
  size_t bucketIndex = 0;
  for (const char first : alphabet) {
    Sha256 bucket;
    const auto check = [&](const std::string &input) {
      const std::string output = current.Convert(input);
      FeedConversion(bucket, input, output);
      FeedConversion(all, input, output);
      outputBytes += output.size();
      ++compared;
    };
    check(std::string(1, first));
    for (const char second : alphabet) {
      const std::string pair{first, second};
      check(pair);
      for (const char third : alphabet) {
        check(pair + third);
      }
    }
    const std::string bucketDigest = bucket.HexDigest();
    if (bucketDigest != kBucketDigests[bucketIndex]) {
      std::cerr << "[KHIPRO GOLDEN] first key '" << first << "' digest " << bucketDigest
                << " != pinned " << kBucketDigests[bucketIndex] << '\n';
    }
    EXPECT_EQ(bucketDigest, std::string(kBucketDigests[bucketIndex]));
    ++bucketIndex;
  }

  // Curated corpus, asserted verbatim and folded into the overall digest.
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
    const std::string actual = current.Convert(input);
    if (actual != expected) {
      std::cerr << "[KHIPRO GOLDEN] corpus input='" << input << "' expected='" << expected
                << "' actual='" << actual << "'\n";
    }
    EXPECT_EQ(actual, std::string(expected));
    FeedConversion(all, std::string(input), actual);
    outputBytes += actual.size();
    ++compared;
  }

  constexpr size_t alphabetSize = alphabet.size();
  constexpr size_t expectedCases = alphabetSize + (alphabetSize * alphabetSize) +
                                   (alphabetSize * alphabetSize * alphabetSize) + kCorpus.size();
  EXPECT_EQ(compared, expectedCases);
  EXPECT_EQ(compared, size_t{333366});
  EXPECT_EQ(outputBytes, uint64_t{2077888});
  EXPECT_EQ(all.HexDigest(),
            std::string("5b289c0c2c80ec9d7228920f69fab1326b9bca91ca88f06bc2c9cff81585c0d1"));
}
