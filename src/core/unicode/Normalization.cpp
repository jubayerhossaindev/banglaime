#include "Normalization.h"

#include "Unicode.h"

namespace suborno::engine::unicode {
std::string Normalize(std::string_view input) {
  return NormalizeConsecutiveKarsUtf8(input);
}
} // namespace suborno::engine::unicode