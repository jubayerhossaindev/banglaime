// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SUBORNO_CORE_COMPOSITION_COMPOSITION_ENGINE_H
#define SUBORNO_CORE_COMPOSITION_COMPOSITION_ENGINE_H

#include <string>

#include "CompositionState.h"

namespace suborno::engine {

class CompositionEngine {
public:
  [[nodiscard]] const CompositionState &State() const noexcept {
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

#endif // SUBORNO_CORE_COMPOSITION_COMPOSITION_ENGINE_H
