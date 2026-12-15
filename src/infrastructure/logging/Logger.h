#pragma once

#include <string>

namespace suborno::infrastructure {
class Logger {
public:
  void Add(std::string message);
  const std::string &Contents() const noexcept {
    return contents_;
  }

private:
  std::string contents_;
};
} // namespace suborno::infrastructure
