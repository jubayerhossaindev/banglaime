#pragma once

#include "../../core/phonetic/ImeEngine.h"

namespace suborno::app {
class InputService {
public:
  engine::ImeEngine &Engine() noexcept {
    return engine_;
  }
  const engine::ImeEngine &Engine() const noexcept {
    return engine_;
  }

private:
  engine::ImeEngine engine_;
};
} // namespace suborno::app
