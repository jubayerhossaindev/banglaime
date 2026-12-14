#pragma once

#include <string>
#include <string_view>

namespace suborno::engine {

class KeyboardMapper {
 public:
  static char32_t MapAscii(char ascii);
  static std::string MapLatinText(std::string_view text);
};

}  // namespace suborno::engine