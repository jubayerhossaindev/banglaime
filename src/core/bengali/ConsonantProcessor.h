#pragma once

#include "../unicode/Unicode.h"

namespace suborno::engine {
inline bool IsBengaliConsonant(char32_t cp) noexcept {
  return unicode::IsBengaliConsonant(cp);
}
} // namespace suborno::engine