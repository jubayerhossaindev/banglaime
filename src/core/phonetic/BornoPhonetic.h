// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SUBORNO_CORE_PHONETIC_BORNO_PHONETIC_H
#define SUBORNO_CORE_PHONETIC_BORNO_PHONETIC_H

#include <string>
#include <string_view>

#include "Dictionary.h"

namespace suborno::engine {

// Borno phonetic layout: converts a Latin key sequence into Bengali
// Unicode text (UTF-8). The converter is stateless; Convert is static
// and may be called concurrently.
//
// When a dictionary is supplied and auto-correct is enabled, a whole
// input that the dictionary maps to itself is returned unchanged, and
// any other mapped input is replaced by its dictionary value before
// conversion. Backslash runs in the (possibly replaced) text act as
// escape markers that switch the preceding text between converted and
// literal form; see the implementation for the exact run-length rules.
class BornoPhonetic {
public:
  BornoPhonetic() = default;

  static std::string Convert(std::string_view input, const AutoCorrectDictionary *dict = nullptr,
                             bool autoCorrectEnabled = true);
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_BORNO_PHONETIC_H
