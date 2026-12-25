// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Single source of truth for the product version (owner decision
// 2026-12-26: version 0.1.0). cmake/Version.cmake parses the three
// numeric constants below; every other surface (installer, Welcome,
// About, Settings, update notification, uninstall DisplayVersion,
// exe/DLL version resources, release workflow, docs, tests) must
// derive from here. The DLL filename never carries a version:
// it is always SubornoIME.dll.
#ifndef SUBORNO_CORE_COMMON_SUBORNO_VERSION_H
#define SUBORNO_CORE_COMMON_SUBORNO_VERSION_H

#include <string_view>

namespace suborno::version {

inline constexpr int kMajor = 0;
inline constexpr int kMinor = 1;
inline constexpr int kPatch = 0;
inline constexpr std::string_view kString = "0.1.0";
inline constexpr std::string_view kFileString = "0.1.0.0";
inline constexpr std::wstring_view kStringW = L"0.1.0";
inline constexpr std::wstring_view kFileStringW = L"0.1.0.0";
inline constexpr std::wstring_view kBanglaW = L"০.১.০";

} // namespace suborno::version

#endif
