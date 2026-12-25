// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PayloadArchive.h"
#include "test_framework.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace suborno::installer_payload;

std::vector<std::uint8_t> Bytes(const std::string &text) {
  return {text.begin(), text.end()};
}

std::vector<std::uint8_t> Packed() {
  std::vector<InputEntry> entries;
  entries.push_back(
      InputEntry{.path = "Suborno.exe", .flags = kEntryFlagExecutable, .data = Bytes("host")});
  entries.push_back(InputEntry{
      .path = "assets/dictionaries/autocorrect.sbd",
      .flags = 0,
      .data = Bytes("dictionary"),
  });
  std::vector<std::uint8_t> output;
  std::string error;
  EXPECT_TRUE(AppendPayload(Bytes("MZ-setup"), entries, "0.1.0", output, error));
  EXPECT_TRUE(error.empty());
  return output;
}

} // namespace

SUBORNO_TEST(PayloadArchive, Sha256KnownVector) {
  const auto digest = Sha256(Bytes("abc"));
  EXPECT_EQ(digest[0], 0xBAU);
  EXPECT_EQ(digest[1], 0x78U);
  EXPECT_EQ(digest[2], 0x16U);
  EXPECT_EQ(digest[3], 0xBFU);
  EXPECT_EQ(digest[31], 0xADU);
}

SUBORNO_TEST(PayloadArchive, RoundTripAndVerify) {
  const std::vector<std::uint8_t> packed = Packed();
  Archive archive;
  std::string error;
  EXPECT_TRUE(ParseArchive(packed, archive, error));
  EXPECT_EQ(archive.version, std::string("0.1.0"));
  EXPECT_EQ(archive.entries.size(), std::size_t{2});
  EXPECT_TRUE(VerifyArchive(packed, archive, error));
  std::span<const std::uint8_t> data;
  EXPECT_TRUE(EntryData(packed, archive, archive.entries[1], data, error));
  EXPECT_EQ(std::string(data.begin(), data.end()), std::string("dictionary"));
}

SUBORNO_TEST(PayloadArchive, RejectsCorruptionAndTruncation) {
  std::vector<std::uint8_t> packed = Packed();
  packed[packed.size() - kFooterSize - 1U] ^= 0xFFU;
  Archive archive;
  std::string error;
  EXPECT_FALSE(ParseArchive(packed, archive, error));

  packed = Packed();
  packed.pop_back();
  EXPECT_FALSE(ParseArchive(packed, archive, error));
}

SUBORNO_TEST(PayloadArchive, RejectsTraversalDuplicateAndUnknownFlags) {
  std::vector<std::uint8_t> output;
  std::string error;
  EXPECT_FALSE(AppendPayload(Bytes("MZ"),
                             {InputEntry{.path = "../evil.dll", .flags = 0, .data = Bytes("x")}},
                             "0.1.0", output, error));
  EXPECT_FALSE(AppendPayload(Bytes("MZ"),
                             {
                                 InputEntry{.path = "a.txt", .flags = 0, .data = Bytes("x")},
                                 InputEntry{.path = "a.txt", .flags = 0, .data = Bytes("y")},
                             },
                             "0.1.0", output, error));
  EXPECT_FALSE(AppendPayload(Bytes("MZ"),
                             {InputEntry{.path = "a.txt", .flags = 0x8000U, .data = Bytes("x")}},
                             "0.1.0", output, error));
  EXPECT_FALSE(IsSafeRelativePath("C:/evil.dll"));
  EXPECT_FALSE(IsSafeRelativePath("assets//evil.dll"));
  EXPECT_FALSE(IsSafeRelativePath("CON"));
  EXPECT_FALSE(IsSafeRelativePath("assets/AUX.txt"));
  EXPECT_FALSE(IsSafeRelativePath("assets/COM1.dll"));
  EXPECT_FALSE(IsSafeRelativePath("assets/name."));
  EXPECT_FALSE(IsSafeRelativePath("assets/name "));
  EXPECT_FALSE(IsSafeRelativePath(std::string(256, 'a')));
  EXPECT_TRUE(IsSafeRelativePath("assets/icons/suborno.ico"));
  EXPECT_FALSE(AppendPayload(Bytes("MZ"),
                             {
                                 InputEntry{.path = "Suborno.exe", .flags = 0, .data = Bytes("x")},
                                 InputEntry{.path = "suborno.exe", .flags = 0, .data = Bytes("y")},
                             },
                             "0.1.0", output, error));
}

SUBORNO_TEST(PayloadArchive, IgnoresAuthenticodeCertificateSuffix) {
  std::vector<std::uint8_t> executable(512U, 0U);
  executable[0] = 'M';
  executable[1] = 'Z';
  const std::uint32_t peOffset = 128U;
  executable[0x3CU] = static_cast<std::uint8_t>(peOffset);
  executable[peOffset] = 'P';
  executable[peOffset + 1U] = 'E';
  const std::uint16_t optionalSize = 240U;
  executable[peOffset + 20U] = static_cast<std::uint8_t>(optionalSize & 0xFFU);
  executable[peOffset + 21U] = static_cast<std::uint8_t>(optionalSize >> 8U);
  const std::size_t optionalOffset = peOffset + 24U;
  executable[optionalOffset] = 0x0BU;
  executable[optionalOffset + 1U] = 0x02U;
  std::vector<InputEntry> entries;
  entries.push_back(InputEntry{
      .path = "Suborno.exe",
      .flags = kEntryFlagExecutable,
      .data = Bytes("host"),
  });
  std::vector<std::uint8_t> packed;
  std::string error;
  EXPECT_TRUE(AppendPayload(executable, entries, "0.1.0", packed, error));
  const auto certificateOffset = static_cast<std::uint32_t>(packed.size());
  const std::uint32_t certificateSize = 16U;
  const std::size_t directoryOffset = optionalOffset + std::size_t{144};
  for (unsigned int shift = 0; shift < 32U; shift += 8U) {
    packed[directoryOffset + (shift / 8U)] =
        static_cast<std::uint8_t>((certificateOffset >> shift) & 0xFFU);
    packed[directoryOffset + 4U + (shift / 8U)] =
        static_cast<std::uint8_t>((certificateSize >> shift) & 0xFFU);
  }
  packed.insert(packed.end(), certificateSize, 0xA5U);
  Archive archive;
  EXPECT_TRUE(ParseArchive(packed, archive, error));
  EXPECT_TRUE(VerifyArchive(packed, archive, error));
}
