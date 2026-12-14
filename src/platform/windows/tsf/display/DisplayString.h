#pragma once

#include <string>

namespace suborno::tsf {
inline std::wstring ToWide(const std::string &text) {
  return std::wstring(text.begin(), text.end());
}
} // namespace suborno::tsf