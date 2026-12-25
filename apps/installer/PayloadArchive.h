// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SUBORNO_APPS_INSTALLER_PAYLOAD_ARCHIVE_H
#define SUBORNO_APPS_INSTALLER_PAYLOAD_ARCHIVE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace suborno::installer_payload {

inline constexpr std::string_view kArchiveMagic = "SUBORNO-PAYLOAD1";
inline constexpr std::string_view kFooterMagic = "SUBORNO-SETUP-END1";
inline constexpr std::uint32_t kFormatVersion = 1;
inline constexpr std::size_t kFooterSize = 72;
inline constexpr std::uint32_t kEntryFlagExecutable = 1U;

struct Entry {
  std::string path;
  std::uint64_t size = 0;
  std::uint64_t offset = 0;
  std::uint32_t flags = 0;
  std::array<std::uint8_t, 32> sha256{};
};

struct Archive {
  std::string version;
  std::uint64_t payloadOffset = 0;
  std::uint64_t archiveSize = 0;
  std::vector<Entry> entries;
};

struct InputEntry {
  std::string path;
  std::uint32_t flags = 0;
  std::vector<std::uint8_t> data;
};

[[nodiscard]] std::array<std::uint8_t, 32> Sha256(std::span<const std::uint8_t> data);
[[nodiscard]] bool IsSafeRelativePath(const std::string &path);
[[nodiscard]] bool AppendPayload(std::span<const std::uint8_t> executable,
                                 const std::vector<InputEntry> &entries, const std::string &version,
                                 std::vector<std::uint8_t> &output, std::string &error);
[[nodiscard]] bool ParseArchive(std::span<const std::uint8_t> file, Archive &archive,
                                std::string &error);
[[nodiscard]] bool VerifyArchive(std::span<const std::uint8_t> file, const Archive &archive,
                                 std::string &error);
[[nodiscard]] bool EntryData(std::span<const std::uint8_t> file, const Archive &archive,
                             const Entry &entry, std::span<const std::uint8_t> &data,
                             std::string &error);

} // namespace suborno::installer_payload

#endif // SUBORNO_APPS_INSTALLER_PAYLOAD_ARCHIVE_H
