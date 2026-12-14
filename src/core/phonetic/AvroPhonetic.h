// SPDX-License-Identifier: GPL-3.0-or-later
/*
 *  Suborno IME - AvroPhonetic C++23 Wrapper
 *  Derived from cppAvroPhonetic - C++ implementation of Avro Phonetic
 *  Copyright (C) 2014-2015 Muhammad Mominul Huque <nahidbinbaten1995@gmail.com>
 *  Copyright (C) 2026 Jayed Ahsan Saad (BornoTSF)
 *  Copyright (C) 2026 Suborno IME Authors
 */

#pragma once

#include <string>
#include <string_view>

#include "Dictionary.h"

namespace suborno::engine {

class AvroPhonetic {
 public:
  AvroPhonetic() = default;

  std::string Convert(std::string_view englishInput,
                      const AutoCorrectDictionary* dict = nullptr,
                      bool autoCorrectEnabled = true) const;
};

}  // namespace suborno::engine
