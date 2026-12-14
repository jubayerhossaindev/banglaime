#pragma once

#include <string>
#include <string_view>

namespace suborno::engine {

class BengaliProcessor {
 public:
  static bool IsBengaliText(std::string_view text);
  static std::string Normalize(std::string_view text);
};

}  // namespace suborno::engine