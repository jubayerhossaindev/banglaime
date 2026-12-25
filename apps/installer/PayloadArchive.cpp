// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PayloadArchive.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace suborno::installer_payload {
namespace {

constexpr std::size_t kArchiveHeaderSize = 64;
constexpr std::size_t kEntryFixedSize = 2 + 4 + 8 + 8 + 32;
constexpr std::size_t kMaxEntries = 4096;
constexpr std::size_t kMaxPathLength = 512;
constexpr std::uint64_t kMaxArchiveSize = 2ULL * 1024ULL * 1024ULL * 1024ULL;

std::uint32_t RotateRight(std::uint32_t value, std::uint32_t bits) {
  return (value >> bits) | (value << (32U - bits));
}

void AppendU16(std::vector<std::uint8_t> &out, std::uint16_t value) {
  out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((static_cast<unsigned int>(value) >> 8U) & 0xFFU));
}

void AppendU32(std::vector<std::uint8_t> &out, std::uint32_t value) {
  for (unsigned int shift = 0; shift < 32U; shift += 8U) {
    out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
  }
}

void AppendU64(std::vector<std::uint8_t> &out, std::uint64_t value) {
  for (unsigned int shift = 0; shift < 64U; shift += 8U) {
    out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
  }
}

void WriteU32(std::span<std::uint8_t> out, std::size_t offset, std::uint32_t value) {
  for (unsigned int shift = 0; shift < 32U; shift += 8U) {
    out[offset + (shift / 8U)] = static_cast<std::uint8_t>((value >> shift) & 0xFFU);
  }
}

void WriteU64(std::span<std::uint8_t> out, std::size_t offset, std::uint64_t value) {
  for (unsigned int shift = 0; shift < 64U; shift += 8U) {
    out[offset + (shift / 8U)] = static_cast<std::uint8_t>((value >> shift) & 0xFFU);
  }
}

bool ReadU16(std::span<const std::uint8_t> in, std::size_t offset, std::uint16_t &value) {
  if (offset > in.size() || in.size() - offset < 2U) {
    return false;
  }
  value = static_cast<std::uint16_t>(static_cast<unsigned int>(in[offset]) |
                                     (static_cast<unsigned int>(in[offset + 1U]) << 8U));
  return true;
}

bool ReadU32(std::span<const std::uint8_t> in, std::size_t offset, std::uint32_t &value) {
  if (offset > in.size() || in.size() - offset < 4U) {
    return false;
  }
  value = 0;
  for (unsigned int shift = 0; shift < 32U; shift += 8U) {
    value |= static_cast<std::uint32_t>(in[offset + (shift / 8U)]) << shift;
  }
  return true;
}

bool ReadU64(std::span<const std::uint8_t> in, std::size_t offset, std::uint64_t &value) {
  if (offset > in.size() || in.size() - offset < 8U) {
    return false;
  }
  value = 0;
  for (unsigned int shift = 0; shift < 64U; shift += 8U) {
    value |= static_cast<std::uint64_t>(in[offset + (shift / 8U)]) << shift;
  }
  return true;
}

bool AddOverflows(std::uint64_t left, std::uint64_t right, std::uint64_t &result) {
  result = left + right;
  return result < left;
}

std::uint64_t Align8(std::uint64_t value) {
  return (value + 7ULL) & ~7ULL;
}

} // namespace

std::array<std::uint8_t, 32> Sha256(std::span<const std::uint8_t> data) {
  static constexpr std::array<std::uint32_t, 64> kRoundConstants = {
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
  std::array<std::uint32_t, 8> state = {
      0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
      0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
  };
  std::vector<std::uint8_t> padded(data.begin(), data.end());
  const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size()) * 8ULL;
  padded.push_back(0x80U);
  while ((padded.size() % 64U) != 56U) {
    padded.push_back(0U);
  }
  for (int shift = 56; shift >= 0; shift -= 8) {
    padded.push_back(
        static_cast<std::uint8_t>((bitLength >> static_cast<unsigned int>(shift)) & 0xFFULL));
  }

  for (std::size_t block = 0; block < padded.size(); block += 64U) {
    std::array<std::uint32_t, 64> words{};
    for (std::size_t i = 0; i < 16U; ++i) {
      const std::size_t offset = block + (i * 4U);
      words[i] = (static_cast<std::uint32_t>(padded[offset]) << 24U) |
                 (static_cast<std::uint32_t>(padded[offset + 1U]) << 16U) |
                 (static_cast<std::uint32_t>(padded[offset + 2U]) << 8U) |
                 static_cast<std::uint32_t>(padded[offset + 3U]);
    }
    for (std::size_t i = 16U; i < words.size(); ++i) {
      const std::uint32_t s0 = RotateRight(words[i - 15U], 7U) ^ RotateRight(words[i - 15U], 18U) ^
                               (words[i - 15U] >> 3U);
      const std::uint32_t s1 = RotateRight(words[i - 2U], 17U) ^ RotateRight(words[i - 2U], 19U) ^
                               (words[i - 2U] >> 10U);
      words[i] = words[i - 16U] + s0 + words[i - 7U] + s1;
    }
    std::array<std::uint32_t, 8> work = state;
    for (std::size_t i = 0; i < words.size(); ++i) {
      const std::uint32_t sum1 =
          RotateRight(work[4], 6U) ^ RotateRight(work[4], 11U) ^ RotateRight(work[4], 25U);
      const std::uint32_t choose = (work[4] & work[5]) ^ ((~work[4]) & work[6]);
      const std::uint32_t temp1 = work[7] + sum1 + choose + kRoundConstants[i] + words[i];
      const std::uint32_t sum0 =
          RotateRight(work[0], 2U) ^ RotateRight(work[0], 13U) ^ RotateRight(work[0], 22U);
      const std::uint32_t majority =
          (work[0] & work[1]) ^ (work[0] & work[2]) ^ (work[1] & work[2]);
      const std::uint32_t temp2 = sum0 + majority;
      work[7] = work[6];
      work[6] = work[5];
      work[5] = work[4];
      work[4] = work[3] + temp1;
      work[3] = work[2];
      work[2] = work[1];
      work[1] = work[0];
      work[0] = temp1 + temp2;
    }
    for (std::size_t i = 0; i < state.size(); ++i) {
      state[i] += work[i];
    }
  }

  std::array<std::uint8_t, 32> digest{};
  for (std::size_t i = 0; i < state.size(); ++i) {
    for (unsigned int shift = 0; shift < 32U; shift += 8U) {
      digest[(i * 4U) + (shift / 8U)] =
          static_cast<std::uint8_t>((state[i] >> (24U - shift)) & 0xFFU);
    }
  }
  return digest;
}

namespace {
std::string LowerAscii(std::string text) {
  std::ranges::transform(text, text.begin(),
                         [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  return text;
}
} // namespace

bool IsSafeRelativePath(const std::string &path) {
  if (path.empty() || path.size() > kMaxPathLength || path.front() == '/' || path.back() == '/' ||
      path.find('\\') != std::string::npos || path.find(':') != std::string::npos) {
    return false;
  }
  std::size_t start = 0;
  while (start < path.size()) {
    const std::size_t slash = path.find('/', start);
    const std::string component =
        path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    if (component.empty() || component == "." || component == ".." || component.size() > 255 ||
        component.back() == '.' || component.back() == ' ') {
      return false;
    }
    std::string stem = component.substr(0, component.find('.'));
    std::ranges::transform(stem, stem.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    const std::array<const char *, 22> reserved = {
        "CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
        "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
    };
    if (std::ranges::find(reserved, stem) != reserved.end()) {
      return false;
    }
    for (const unsigned char ch : component) {
      if (ch < 0x20U || ch == '<' || ch == '>' || ch == '"' || ch == '|' || ch == '?' ||
          ch == '*') {
        return false;
      }
    }
    if (slash == std::string::npos) {
      break;
    }
    start = slash + 1U;
  }
  return true;
}

bool AppendPayload(std::span<const std::uint8_t> executable, const std::vector<InputEntry> &entries,
                   const std::string &version, std::vector<std::uint8_t> &output,
                   std::string &error) {
  output.clear();
  error.clear();
  if (executable.empty() || entries.empty() || entries.size() > kMaxEntries || version.empty() ||
      version.size() > 15U) {
    error = "invalid payload input";
    return false;
  }
  std::set<std::string> seen;
  std::uint64_t manifestSize = 0;
  for (const InputEntry &entry : entries) {
    if (!IsSafeRelativePath(entry.path) || !seen.insert(LowerAscii(entry.path)).second ||
        (entry.flags & ~kEntryFlagExecutable) != 0U) {
      error = "unsafe or duplicate payload path: " + entry.path;
      return false;
    }
    std::uint64_t next = 0;
    if (AddOverflows(manifestSize, kEntryFixedSize + entry.path.size(), next)) {
      error = "payload manifest overflow";
      return false;
    }
    manifestSize = next;
  }

  std::uint64_t dataOffset = Align8(kArchiveHeaderSize + manifestSize);
  std::vector<Entry> manifest;
  manifest.reserve(entries.size());
  for (const InputEntry &entry : entries) {
    Entry item;
    item.path = entry.path;
    item.size = entry.data.size();
    item.offset = dataOffset;
    item.flags = entry.flags;
    item.sha256 = Sha256(entry.data);
    manifest.push_back(item);
    std::uint64_t next = 0;
    if (AddOverflows(dataOffset, item.size, next) || next > kMaxArchiveSize) {
      error = "payload archive too large";
      return false;
    }
    dataOffset = Align8(next);
  }
  const std::uint64_t archiveSize = dataOffset;

  std::vector<std::uint8_t> archive(static_cast<std::size_t>(archiveSize), 0U);
  std::memcpy(archive.data(), kArchiveMagic.data(), kArchiveMagic.size());
  WriteU32(archive, 16U, kFormatVersion);
  WriteU32(archive, 20U, static_cast<std::uint32_t>(entries.size()));
  WriteU64(archive, 24U, manifestSize);
  WriteU64(archive, 32U, archiveSize);
  std::memcpy(archive.data() + 40U, version.data(), version.size());

  std::size_t cursor = kArchiveHeaderSize;
  for (const Entry &entry : manifest) {
    std::vector<std::uint8_t> fixed;
    AppendU16(fixed, static_cast<std::uint16_t>(entry.path.size()));
    AppendU32(fixed, entry.flags);
    AppendU64(fixed, entry.size);
    AppendU64(fixed, entry.offset);
    fixed.insert(fixed.end(), entry.sha256.begin(), entry.sha256.end());
    std::memcpy(archive.data() + cursor, fixed.data(), fixed.size());
    cursor += fixed.size();
    std::memcpy(archive.data() + cursor, entry.path.data(), entry.path.size());
    cursor += entry.path.size();
  }
  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (!entries[i].data.empty()) {
      std::memcpy(archive.data() + static_cast<std::size_t>(manifest[i].offset),
                  entries[i].data.data(), entries[i].data.size());
    }
  }

  output.assign(executable.begin(), executable.end());
  const std::uint64_t payloadOffset = output.size();
  output.insert(output.end(), archive.begin(), archive.end());
  std::vector<std::uint8_t> footer(kFooterSize, 0U);
  std::memcpy(footer.data(), kFooterMagic.data(), kFooterMagic.size());
  WriteU64(footer, 20U, payloadOffset);
  WriteU64(footer, 28U, archiveSize);
  const auto archiveHash = Sha256(archive);
  std::memcpy(footer.data() + 36U, archiveHash.data(), archiveHash.size());
  WriteU32(footer, 68U, kFormatVersion);
  output.insert(output.end(), footer.begin(), footer.end());
  return true;
}

namespace {
std::size_t LogicalFileSize(std::span<const std::uint8_t> file) {
  // Authenticode appends its certificate table after the payload
  // footer. When that table is the final PE data directory entry,
  // parse the archive in the logical file before the certificate so
  // signing the packed setup does not invalidate the payload format.
  if (file.size() < 64U || file[0] != 'M' || file[1] != 'Z') {
    return file.size();
  }
  std::uint32_t peOffset = 0;
  if (!ReadU32(file, 0x3CU, peOffset) || peOffset > file.size() || file.size() - peOffset < 24U ||
      std::memcmp(file.data() + peOffset, "PE\0\0", 4U) != 0) {
    return file.size();
  }
  std::uint16_t optionalSize = 0;
  if (!ReadU16(file, peOffset + 20U, optionalSize)) {
    return file.size();
  }
  const std::size_t optionalOffset = peOffset + 24U;
  if (optionalOffset > file.size() || optionalSize > file.size() - optionalOffset ||
      optionalSize < 96U) {
    return file.size();
  }
  std::uint16_t magic = 0;
  if (!ReadU16(file, optionalOffset, magic)) {
    return file.size();
  }
  std::size_t directoryDelta = 0U;
  if (magic == 0x20BU) {
    directoryDelta = 112U;
  } else if (magic == 0x10BU) {
    directoryDelta = 96U;
  }
  const std::size_t directoryOffset = optionalOffset + directoryDelta;
  if (directoryOffset == optionalOffset ||
      directoryOffset + (5UZ * 8UZ) > optionalOffset + optionalSize) {
    return file.size();
  }
  std::uint32_t certificateOffset = 0;
  std::uint32_t certificateSize = 0;
  if (!ReadU32(file, directoryOffset + (4UZ * 8UZ), certificateOffset) ||
      !ReadU32(file, directoryOffset + (4UZ * 8UZ) + 4U, certificateSize) ||
      certificateOffset == 0U || certificateSize == 0U || certificateOffset > file.size() ||
      certificateSize > file.size() - certificateOffset ||
      certificateOffset + certificateSize != file.size()) {
    return file.size();
  }
  return certificateOffset;
}
} // namespace

bool ParseArchive(std::span<const std::uint8_t> file, Archive &archive, std::string &error) {
  archive = Archive{};
  error.clear();
  file = file.first(LogicalFileSize(file));
  if (file.size() < kFooterSize + kArchiveHeaderSize) {
    error = "setup payload is missing or truncated";
    return false;
  }
  const std::size_t footerOffset = file.size() - kFooterSize;
  const std::span<const std::uint8_t> footer = file.subspan(footerOffset, kFooterSize);
  if (std::memcmp(footer.data(), kFooterMagic.data(), kFooterMagic.size()) != 0) {
    error = "setup payload footer magic mismatch";
    return false;
  }
  std::uint64_t payloadOffset = 0;
  std::uint64_t archiveSize = 0;
  std::uint32_t footerVersion = 0;
  if (!ReadU64(footer, 20U, payloadOffset) || !ReadU64(footer, 28U, archiveSize) ||
      !ReadU32(footer, 68U, footerVersion) || footerVersion != kFormatVersion ||
      payloadOffset == 0U || archiveSize < kArchiveHeaderSize || archiveSize > kMaxArchiveSize) {
    error = "setup payload footer is invalid";
    return false;
  }
  std::uint64_t expectedFooterOffset = 0;
  if (AddOverflows(payloadOffset, archiveSize, expectedFooterOffset) ||
      expectedFooterOffset != footerOffset) {
    error = "setup payload bounds are invalid";
    return false;
  }
  const std::span<const std::uint8_t> payload =
      file.subspan(static_cast<std::size_t>(payloadOffset), static_cast<std::size_t>(archiveSize));
  std::array<std::uint8_t, 32> expectedHash{};
  std::memcpy(expectedHash.data(), footer.data() + 36U, expectedHash.size());
  if (Sha256(payload) != expectedHash) {
    error = "setup payload archive hash mismatch";
    return false;
  }
  if (std::memcmp(payload.data(), kArchiveMagic.data(), kArchiveMagic.size()) != 0) {
    error = "setup payload archive magic mismatch";
    return false;
  }
  std::uint32_t formatVersion = 0;
  std::uint32_t entryCount = 0;
  std::uint64_t manifestSize = 0;
  std::uint64_t declaredArchiveSize = 0;
  if (!ReadU32(payload, 16U, formatVersion) || !ReadU32(payload, 20U, entryCount) ||
      !ReadU64(payload, 24U, manifestSize) || !ReadU64(payload, 32U, declaredArchiveSize) ||
      formatVersion != kFormatVersion || entryCount == 0U || entryCount > kMaxEntries ||
      declaredArchiveSize != archiveSize || manifestSize > archiveSize ||
      kArchiveHeaderSize + manifestSize > archiveSize) {
    error = "setup payload header is invalid";
    return false;
  }
  const char *versionBegin = reinterpret_cast<const char *>(payload.data() + 40U);
  std::size_t versionLength = 0;
  while (versionLength < 16U && versionBegin[versionLength] != '\0') {
    ++versionLength;
  }
  archive.version.assign(versionBegin, versionLength);
  if (archive.version.empty()) {
    error = "setup payload version is missing";
    return false;
  }
  archive.payloadOffset = payloadOffset;
  archive.archiveSize = archiveSize;

  std::size_t cursor = kArchiveHeaderSize;
  const std::size_t manifestEnd = cursor + static_cast<std::size_t>(manifestSize);
  std::set<std::string> seen;
  std::vector<std::pair<std::uint64_t, std::uint64_t>> ranges;
  for (std::uint32_t i = 0; i < entryCount; ++i) {
    std::uint16_t pathLength = 0;
    Entry entry;
    if (!ReadU16(payload, cursor, pathLength) || pathLength == 0U || pathLength > kMaxPathLength ||
        cursor + kEntryFixedSize + pathLength > manifestEnd ||
        !ReadU32(payload, cursor + 2U, entry.flags) || !ReadU64(payload, cursor + 6U, entry.size) ||
        !ReadU64(payload, cursor + 14U, entry.offset)) {
      error = "setup payload manifest entry is truncated";
      return false;
    }
    std::memcpy(entry.sha256.data(), payload.data() + cursor + 22U, entry.sha256.size());
    entry.path.assign(reinterpret_cast<const char *>(payload.data() + cursor + kEntryFixedSize),
                      pathLength);
    cursor += kEntryFixedSize + pathLength;
    std::uint64_t entryEnd = 0;
    if (!IsSafeRelativePath(entry.path) || !seen.insert(LowerAscii(entry.path)).second ||
        (entry.flags & ~kEntryFlagExecutable) != 0U ||
        entry.offset < Align8(kArchiveHeaderSize + manifestSize) ||
        AddOverflows(entry.offset, entry.size, entryEnd) || entryEnd > archiveSize) {
      error = "setup payload manifest entry is unsafe: " + entry.path;
      return false;
    }
    ranges.emplace_back(entry.offset, entryEnd);
    archive.entries.push_back(std::move(entry));
  }
  if (cursor != manifestEnd) {
    error = "setup payload manifest size mismatch";
    return false;
  }
  std::ranges::sort(ranges);
  for (std::size_t i = 1; i < ranges.size(); ++i) {
    if (ranges[i].first < ranges[i - 1U].second) {
      error = "setup payload entries overlap";
      return false;
    }
  }
  return true;
}

bool EntryData(std::span<const std::uint8_t> file, const Archive &archive, const Entry &entry,
               std::span<const std::uint8_t> &data, std::string &error) {
  error.clear();
  std::uint64_t absoluteOffset = 0;
  std::uint64_t absoluteEnd = 0;
  if (AddOverflows(archive.payloadOffset, entry.offset, absoluteOffset) ||
      AddOverflows(absoluteOffset, entry.size, absoluteEnd) || absoluteEnd > file.size()) {
    error = "setup payload entry bounds are invalid: " + entry.path;
    return false;
  }
  data =
      file.subspan(static_cast<std::size_t>(absoluteOffset), static_cast<std::size_t>(entry.size));
  if (Sha256(data) != entry.sha256) {
    error = "setup payload entry hash mismatch: " + entry.path;
    return false;
  }
  return true;
}

bool VerifyArchive(std::span<const std::uint8_t> file, const Archive &archive, std::string &error) {
  for (const Entry &entry : archive.entries) {
    std::span<const std::uint8_t> data;
    if (!EntryData(file, archive, entry, data, error)) {
      return false;
    }
  }
  error.clear();
  return true;
}

} // namespace suborno::installer_payload
