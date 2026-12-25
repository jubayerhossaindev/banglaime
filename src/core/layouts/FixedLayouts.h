// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_CORE_LAYOUTS_FIXED_LAYOUTS_H
#define SUBORNO_CORE_LAYOUTS_FIXED_LAYOUTS_H

#include <string>
#include <string_view>

#include "Types.h"

namespace suborno::engine {

// Fixed (non-phonetic) Bengali keyboard layouts: National (Jatiyo) and
// Probhat. Each converter takes the raw typed key sequence and returns the
// Bengali text in Unicode order. In Traditional style the typist enters
// ি/ে/ৈ before the consonant cluster they belong to, and the converter
// moves them behind it; in Normal style they are typed after the cluster.
// Both styles also place a typed reph before its cluster and move a kar
// typed before a র-ফলা/য-ফলা to after the phala.
class FixedLayouts {
public:
  static std::string ConvertNational(std::string_view asciiInput, TypingStyle style);
  static std::string ConvertProbhat(std::string_view asciiInput, TypingStyle style);
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_LAYOUTS_FIXED_LAYOUTS_H
