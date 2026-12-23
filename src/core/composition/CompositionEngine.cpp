// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "CompositionEngine.h"

#include <utility>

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
  // Move the composed text out before clearing: Clear() also resets
  // committedUtf8, so returning state_.committedUtf8 after Clear() would
  // always yield an empty string.
  std::string committed = std::move(state_.composedUtf8);
  state_.Clear();
  return committed;
}

void CompositionEngine::SetComposed(std::string composed) {
  state_.composedUtf8 = std::move(composed);
  state_.composing = !state_.rawKeys.empty();
  state_.handled = true;
}

} // namespace suborno::engine
