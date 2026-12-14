#include "GraphemeProcessor.h"

#include "Unicode.h"

namespace suborno::engine::unicode {
std::vector<std::string> ProcessGraphemes(std::string_view input) {
  return SplitGraphemeClustersUtf8(input);
}
} // namespace suborno::engine::unicode