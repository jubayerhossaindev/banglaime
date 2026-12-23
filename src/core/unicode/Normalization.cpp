// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Normalization.h"

#include <string>
#include <string_view>

#include "Unicode.h"

namespace suborno::engine::unicode {
std::string Normalize(std::string_view input) {
  return NormalizeConsecutiveKarsUtf8(input);
}
} // namespace suborno::engine::unicode
