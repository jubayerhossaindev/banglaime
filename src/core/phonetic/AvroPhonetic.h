// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room Avro phonetic transliteration: converts Roman-letter input
// typed in the Avro phonetic scheme to Bangla text.  See AvroPhonetic.cpp
// for the scanner design.

#ifndef SUBORNO_CORE_PHONETIC_AVRO_PHONETIC_H
#define SUBORNO_CORE_PHONETIC_AVRO_PHONETIC_H

#include <string>
#include <string_view>

#include "Dictionary.h"

namespace suborno::engine {

class AvroPhonetic {
public:
  AvroPhonetic() = default;

  static std::string Convert(std::string_view english_input,
                             const AutoCorrectDictionary *dict = nullptr,
                             bool auto_correct_enabled = true);
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_PHONETIC_AVRO_PHONETIC_H
