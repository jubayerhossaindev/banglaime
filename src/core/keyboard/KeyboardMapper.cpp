#include "KeyboardMapper.h"

namespace suborno::engine {
char32_t KeyboardMapper::MapAscii(char ascii) {
  return static_cast<char32_t>(ascii);
}
std::string KeyboardMapper::MapLatinText(std::string_view text) {
  return std::string(text);
}
} // namespace suborno::engine