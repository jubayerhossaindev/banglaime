#include "KeyboardEngine.h"

namespace suborno::engine {
std::string KeyboardEngine::Process(std::string_view input) const {
  return enabled_ ? std::string(input) : std::string{};
}
} // namespace suborno::engine