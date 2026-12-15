#pragma once

#include <string>

namespace suborno::app {
class DiagnosticsService {
public:
  void Add(std::string message) {
    log_.append(message).push_back('\n');
  }
  const std::string &Log() const noexcept {
    return log_;
  }
  void Clear() noexcept {
    log_.clear();
  }

private:
  std::string log_;
};
} // namespace suborno::app
