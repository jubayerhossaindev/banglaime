#pragma once

#include "../unicode/Unicode.h"

namespace suborno::engine {
inline bool IsBengaliKar(char32_t cp) noexcept {
  return unicode::IsBengaliKarSign(cp);
}
} // namespace suborno::engine