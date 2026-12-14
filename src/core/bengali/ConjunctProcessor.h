#pragma once

#include "../unicode/Unicode.h"

namespace suborno::engine {
inline bool IsConjunctJoin(char32_t cp) noexcept {
  return cp == unicode::kBengaliHasanta;
}
} // namespace suborno::engine