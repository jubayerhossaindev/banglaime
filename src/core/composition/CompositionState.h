#pragma once

#include <string>

namespace suborno::engine {

struct CompositionState {
  std::string rawKeys;
  std::string composedUtf8;
  std::string committedUtf8;
  bool composing = false;
  bool handled = false;

  void Clear() noexcept {
    rawKeys.clear();
    composedUtf8.clear();
    committedUtf8.clear();
    composing = false;
    handled = false;
  }
};

}  // namespace suborno::engine