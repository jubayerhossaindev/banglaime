#include "CompositionEngine.h"

namespace suborno::engine {

void CompositionEngine::Append(char c) {
  state_.rawKeys.push_back(c);
  state_.handled = true;
  state_.composing = true;
}

bool CompositionEngine::Backspace() {
  if (state_.rawKeys.empty()) {
    state_.composing = false;
    return false;
  }
  state_.rawKeys.pop_back();
  state_.composing = !state_.rawKeys.empty();
  state_.handled = true;
  return state_.composing;
}

void CompositionEngine::Cancel() {
  state_.Clear();
}

std::string CompositionEngine::Commit() {
  state_.committedUtf8 = state_.composedUtf8;
  state_.Clear();
  return state_.committedUtf8;
}

void CompositionEngine::SetComposed(std::string composed) {
  state_.composedUtf8 = std::move(composed);
  state_.composing = !state_.rawKeys.empty();
  state_.handled = true;
}

}  // namespace suborno::engine