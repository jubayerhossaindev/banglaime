#pragma once

#include "../unicode/Unicode.h"

namespace suborno::engine {
inline bool IsBengaliVowel(char32_t cp) noexcept {
  return unicode::IsBengaliIndependentVowel(cp);
}
} // namespace suborno::engine