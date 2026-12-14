#pragma once

#include <string>

namespace suborno::diagnostics {
class DiagnosticsWindow {
public:
  void AddLine(std::string line) {
    log_.append(line).push_back('\n');
  }
  const std::string &Log() const noexcept {
    return log_;
  }

private:
  std::string log_;
};
} // namespace suborno::diagnostics