#include "TextConverter.h"

#include "../phonetic/ImeEngine.h"

namespace suborno::engine {
std::string ConvertText(std::string_view input) {
  ImeEngine ime;
  return ime.ConvertString(input);
}
} // namespace suborno::engine