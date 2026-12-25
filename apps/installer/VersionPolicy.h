// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Portable installer version policy (no Windows headers, unit-tested
// on Linux). Product version is 0.1.0 (owner decision 2026-12-26).
// An older installed 1.0.8 is a legacy migration, not a downgrade:
// it must install/update without a block or fear message, preserving
// settings and learned words. Any other newer installed version is
// still a downgrade (GUI asks, silent refuses); an unparseable
// recorded version is treated as downgrade-risk.
#ifndef SUBORNO_APPS_INSTALLER_VERSION_POLICY_H
#define SUBORNO_APPS_INSTALLER_VERSION_POLICY_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <ranges>
#include <string_view>

namespace suborno::installer {

struct ParsedVersion {
  std::array<int, 4> parts{0, 0, 0, 0};
  bool valid = false;
};

[[nodiscard]] inline ParsedVersion ParseVersion(std::wstring_view version) {
  ParsedVersion parsed;
  if (version.empty()) {
    return parsed;
  }
  std::size_t start = 0;
  for (std::size_t i = 0; i < parsed.parts.size(); ++i) {
    const std::size_t dot = version.find(L'.', start);
    const std::wstring_view component = version.substr(
        start, dot == std::wstring_view::npos ? std::wstring_view::npos : dot - start);
    if (component.empty() || component.size() > 9 ||
        !std::ranges::all_of(component, [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; })) {
      return ParsedVersion{};
    }
    const long long value =
        std::accumulate(component.begin(), component.end(), 0LL,
                        [](long long total, wchar_t ch) { return (total * 10) + (ch - L'0'); });
    if (value > 100000000LL) {
      return ParsedVersion{};
    }
    parsed.parts[i] = static_cast<int>(value);
    if (dot == std::wstring_view::npos) {
      parsed.valid = true;
      return parsed;
    }
    start = dot + 1U;
    if (start >= version.size()) {
      return ParsedVersion{};
    }
  }
  return ParsedVersion{};
}

// The one legacy build that migrates forward to 0.1.0 even though
// its number is larger. Exact match only; nothing else is exempt.
[[nodiscard]] inline bool IsLegacyMigrationVersion(std::wstring_view installedVersion,
                                                   std::wstring_view currentVersion) {
  const ParsedVersion installed = ParseVersion(installedVersion);
  const ParsedVersion current = ParseVersion(currentVersion);
  return installed.valid && current.valid && installed.parts == std::array<int, 4>{1, 0, 8, 0} &&
         current.parts == std::array<int, 4>{0, 1, 0, 0};
}

[[nodiscard]] inline bool IsDowngradeVersion(std::wstring_view installedVersion,
                                             std::wstring_view currentVersion) {
  if (installedVersion.empty()) {
    return false;
  }
  if (IsLegacyMigrationVersion(installedVersion, currentVersion)) {
    return false;
  }
  const ParsedVersion installed = ParseVersion(installedVersion);
  const ParsedVersion current = ParseVersion(currentVersion);
  if (!installed.valid || !current.valid) {
    return true;
  }
  return installed.parts > current.parts;
}

} // namespace suborno::installer

#endif
