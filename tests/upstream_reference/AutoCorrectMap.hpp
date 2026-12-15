// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only stub for the pinned upstream Avro parser.
// Autocorrect is deliberately disabled so this fixture compares transliteration
// only; production Suborno autocorrect remains covered by its own tests.
#pragma once
#include <string>

inline bool getAutoCorrect(const std::string& input, std::string& output) {
  output = input;
  return false;
}
