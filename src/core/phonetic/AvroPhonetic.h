// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room Avro phonetic transliteration: converts Roman-letter input
// typed in the Avro phonetic scheme to Bangla text.  See AvroPhonetic.cpp
// for the scanner design.

#pragma once

#include <string>
#include <string_view>

#include "Dictionary.h"

namespace suborno::engine {

class AvroPhonetic {
public:
  AvroPhonetic() = default;

  std::string Convert(std::string_view english_input, const AutoCorrectDictionary *dict = nullptr,
                      bool auto_correct_enabled = true) const;
};

} // namespace suborno::engine
