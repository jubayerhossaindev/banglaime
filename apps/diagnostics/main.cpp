// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "DiagnosticsWindow.h"

#include <iostream>

int main() {
  suborno::diagnostics::DiagnosticsWindow window;
  window.AddLine("Suborno diagnostics ready");
  std::cout << window.Log();
  return 0;
}
