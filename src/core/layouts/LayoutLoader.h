#pragma once

#include <string>

namespace suborno::engine {
class LayoutLoader {
public:
  static bool Exists(const std::string &path) noexcept;
};
} // namespace suborno::engine