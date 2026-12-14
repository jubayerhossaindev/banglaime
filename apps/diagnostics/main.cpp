#include "DiagnosticsWindow.h"

#include <iostream>

int main() {
  suborno::diagnostics::DiagnosticsWindow window;
  window.AddLine("Suborno diagnostics ready");
  std::cout << window.Log();
  return 0;
}
