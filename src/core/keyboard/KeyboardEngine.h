#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace suborno::engine {

class KeyboardEngine {
public:
  void SetEnabled(bool enabled) noexcept {
    enabled_ = enabled;
  }
  bool IsEnabled() const noexcept {
    return enabled_;
  }
  std::string Process(std::string_view input) const;

private:
  bool enabled_ = true;
};

} // namespace suborno::engine