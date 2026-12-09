// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF National & Probhat layouts (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include <string>
#include <string_view>

#include "Types.h"

namespace suborno::engine {

// Zero-Boost deterministic Unicode layout engine for National (Jatiyo) and Probhat.
// Supports Normal (post-base kar) and Traditional (pre-base kar reordering across
// arbitrary-length Bengali conjunct clusters C(্C)*), reph placement, and phala reordering.
class FixedLayouts {
 public:
  static std::string ConvertNational(std::string_view asciiInput, TypingStyle style);
  static std::string ConvertProbhat(std::string_view asciiInput, TypingStyle style);
};

}  // namespace suborno::engine
