// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SUBORNO_SRC_CORE_UNICODE_NORMALIZATION_H
#define SUBORNO_SRC_CORE_UNICODE_NORMALIZATION_H

#include <string>
#include <string_view>

namespace suborno::engine::unicode {
std::string Normalize(std::string_view input);
} // namespace suborno::engine::unicode

#endif // SUBORNO_SRC_CORE_UNICODE_NORMALIZATION_H
