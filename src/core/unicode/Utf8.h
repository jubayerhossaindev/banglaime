#pragma once

#include "Unicode.h"

namespace suborno::engine::unicode {
inline std::u32string Utf8ToUtf32(std::string_view value) {
  return ::suborno::engine::unicode::Utf8ToUtf32(value);
}
} // namespace suborno::engine::unicode