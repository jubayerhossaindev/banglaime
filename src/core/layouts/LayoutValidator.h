#pragma once

#include <string_view>

namespace suborno::engine {
inline bool ValidateLayoutName(std::string_view name) {
  return !name.empty() && name.size() <= 64;
}
} // namespace suborno::engine