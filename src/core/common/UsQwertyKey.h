// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_CORE_COMMON_US_QWERTY_KEY_H
#define SUBORNO_CORE_COMMON_US_QWERTY_KEY_H

#include <array>
#include <cstdint>

namespace suborno::engine {

// Physical-key translation through Suborno's own US QWERTY table.
//
// This must never call LoadKeyboardLayout/ToUnicodeEx in the key path.
// Proven on the user PC (2026-12-23): the first OnTestKeyDown loaded
// the English layout (NtUserLoadKeyboardLayoutEx), which deactivated
// the Bangla (0x0845) profile inside the callback -- Unadvise, Suborno
// INACTIVE, US layout ACTIVE, pfEaten=1, OnKeyDown never arrived, the
// first letter was lost and the rest typed Roman. A second Win+Space
// then worked only because the layout was already cached.
//
// Virtual-key codes are the documented Windows VK_* values, spelled as
// numbers so this header stays portable and unit-testable on Linux.
// Returns the printable ASCII character (0x21-0x7E) or '\0'.
constexpr char UsQwertyChar(std::uint32_t vk, bool shift, bool capsLock) noexcept {
  if (vk >= 0x41 && vk <= 0x5A) { // VK_A..VK_Z
    const bool upper = shift != capsLock;
    return static_cast<char>((upper ? 'A' : 'a') + (vk - 0x41));
  }
  if (vk >= 0x30 && vk <= 0x39) { // VK_0..VK_9
    constexpr std::array<char, 10> kShifted{')', '!', '@', '#', '$', '%', '^', '&', '*', '('};
    return shift ? kShifted[vk - 0x30] : static_cast<char>('0' + (vk - 0x30));
  }
  switch (vk) {
  case 0xBA: // VK_OEM_1
    return shift ? ':' : ';';
  case 0xBB: // VK_OEM_PLUS
    return shift ? '+' : '=';
  case 0xBC: // VK_OEM_COMMA
    return shift ? '<' : ',';
  case 0xBD: // VK_OEM_MINUS
    return shift ? '_' : '-';
  case 0xBE: // VK_OEM_PERIOD
    return shift ? '>' : '.';
  case 0xBF: // VK_OEM_2
    return shift ? '?' : '/';
  case 0xC0: // VK_OEM_3
    return shift ? '~' : '`';
  case 0xDB: // VK_OEM_4
    return shift ? '{' : '[';
  case 0xDC: // VK_OEM_5
    return shift ? '|' : '\\';
  case 0xDD: // VK_OEM_6
    return shift ? '}' : ']';
  case 0xDE: // VK_OEM_7
    return shift ? '"' : '\'';
  default:
    return '\0';
  }
}

} // namespace suborno::engine

#endif // SUBORNO_CORE_COMMON_US_QWERTY_KEY_H
