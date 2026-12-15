#include "BengaliProcessor.h"
#include "../unicode/Unicode.h"

namespace suborno::engine {

bool BengaliProcessor::IsBengaliText(std::string_view text) {
  for (char32_t cp : unicode::Utf8ToUtf32(text)) {
    if (cp >= 0x0980 && cp <= 0x09FF)
      return true;
  }
  return false;
}

std::string BengaliProcessor::Normalize(std::string_view text) {
  return unicode::NormalizeConsecutiveKarsUtf8(text);
}

} // namespace suborno::engine