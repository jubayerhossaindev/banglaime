// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>

#include "Dictionary.h"

namespace suborno::engine {

// Borno phonetic layout: converts a Latin key sequence into Bengali
// Unicode text (UTF-8). The converter is stateless; one instance can be
// shared freely and Convert may be called concurrently.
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

  std::string Convert(std::string_view input, const AutoCorrectDictionary *dict = nullptr,
                      bool autoCorrectEnabled = true) const;
};

} // namespace suborno::engine
