// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SUBORNO_DIAGNOSTICS_WINDOW_H
#define SUBORNO_DIAGNOSTICS_WINDOW_H

#include <string>

namespace suborno::diagnostics {
class DiagnosticsWindow {
public:
  void AddLine(const std::string &line) {
    log_.append(line).push_back('\n');
  }
  [[nodiscard]] const std::string &Log() const noexcept {
    return log_;
  }

private:
  std::string log_;
};
} // namespace suborno::diagnostics

#endif // SUBORNO_DIAGNOSTICS_WINDOW_H
