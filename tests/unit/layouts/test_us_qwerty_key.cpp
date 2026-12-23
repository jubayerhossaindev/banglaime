// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "UsQwertyKey.h"
#include "test_framework.h"

#include <cstdint>

namespace {
char Key(std::uint32_t vk, bool shift = false, bool caps = false) {
  return suborno::engine::UsQwertyChar(vk, shift, caps);
}
} // namespace

SUBORNO_TEST(UsQwertyKey, LettersShiftCaps) {
  EXPECT_EQ(Key(0x41), 'a');
  EXPECT_EQ(Key(0x41, true), 'A');
  EXPECT_EQ(Key(0x41, false, true), 'A');
  EXPECT_EQ(Key(0x41, true, true), 'a');
  EXPECT_EQ(Key(0x5A), 'z');
  EXPECT_EQ(Key(0x4D, true), 'M');
}

SUBORNO_TEST(UsQwertyKey, DigitsAndShiftedSymbols) {
  EXPECT_EQ(Key(0x31), '1');
  EXPECT_EQ(Key(0x31, true), '!');
  EXPECT_EQ(Key(0x30, true), ')');
  EXPECT_EQ(Key(0x39, true), '(');
  EXPECT_EQ(Key(0x32, false, true), '2'); // CapsLock never shifts digits
}

SUBORNO_TEST(UsQwertyKey, OemPunctuation) {
  EXPECT_EQ(Key(0xBA), ';');
  EXPECT_EQ(Key(0xBA, true), ':');
  EXPECT_EQ(Key(0xBB, true), '+');
  EXPECT_EQ(Key(0xBC), ',');
  EXPECT_EQ(Key(0xBD, true), '_');
  EXPECT_EQ(Key(0xBE), '.');
  EXPECT_EQ(Key(0xBF, true), '?');
  EXPECT_EQ(Key(0xC0), '`');
  EXPECT_EQ(Key(0xDB, true), '{');
  EXPECT_EQ(Key(0xDC), '\\');
  EXPECT_EQ(Key(0xDD, true), '}');
  EXPECT_EQ(Key(0xDE), '\'');
  EXPECT_EQ(Key(0xDE, true), '"');
}

SUBORNO_TEST(UsQwertyKey, NonPrintableRejected) {
  EXPECT_EQ(Key(0x20), '\0'); // space handled by caller
  EXPECT_EQ(Key(0x0D), '\0'); // return
  EXPECT_EQ(Key(0x08), '\0'); // backspace
  EXPECT_EQ(Key(0x70), '\0'); // F1
  EXPECT_EQ(Key(0x60), '\0'); // numpad 0 handled separately
}
