// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// Pins the semantics of Suborno's own test-only autocorrect stub
// (tests/support/AutoCorrectMap.hpp): it never corrects and always echoes
// its input, so the differential tests compare transliteration only.

#include "AutoCorrectMap.hpp"
#include "test_framework.h"

#include <array>
#include <string>
#include <string_view>

SUBORNO_TEST(AutoCorrectStub, NeverCorrectsAndEchoesInput) {
  constexpr std::array<std::string_view, 6> inputs = {
      "", "ami", "bangla", "বাংলা", "hello-world", "12345",
  };
  for (const std::string_view input : inputs) {
    std::string output = "sentinel";
    EXPECT_FALSE(getAutoCorrect(std::string(input), output));
    EXPECT_EQ(output, std::string(input));
  }
}
