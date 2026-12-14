#pragma once

#include "Unicode.h"

namespace suborno::engine::unicode {
inline std::u16string Utf8ToUtf16(std::string_view value) {
  return ::suborno::engine::unicode::Utf8ToUtf16(value);
}
} // namespace suborno::engine::unicode