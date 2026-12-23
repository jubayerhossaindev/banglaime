// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SUBORNO_CORE_COMPOSITION_COMPOSITION_STATE_H
#define SUBORNO_CORE_COMPOSITION_COMPOSITION_STATE_H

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

} // namespace suborno::engine

#endif // SUBORNO_CORE_COMPOSITION_COMPOSITION_STATE_H
