#pragma once

#include "CompositionState.h"

namespace suborno::engine {

class CompositionEngine {
public:
  const CompositionState &State() const noexcept {
    return state_;
  }
  void Append(char c);
  bool Backspace();
  void Cancel();
  std::string Commit();
  void SetComposed(std::string composed);

private:
  CompositionState state_;
};

} // namespace suborno::engine