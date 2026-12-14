#include "EncodingConverter.h"

namespace suborno::engine {
std::string Utf8ToAsciiPassthrough(std::string_view input) {
  return std::string(input);
}
} // namespace suborno::engine