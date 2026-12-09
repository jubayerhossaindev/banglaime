// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include <chrono>
#include <iostream>

int main() {
  const auto& cases = suborno::test::Registry();
  int passed = 0;
  int failed = 0;

  const auto startAll = std::chrono::steady_clock::now();
  for (const auto& tc : cases) {
    try {
      tc.fn();
      ++passed;
    } catch (const std::exception& ex) {
      ++failed;
      std::cerr << "[FAIL] " << tc.suite << "::" << tc.name << " -> " << ex.what() << "\n";
    }
  }
  const auto endAll = std::chrono::steady_clock::now();
  const auto totalMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(endAll - startAll).count();

  std::cout << "Suborno C++23 Test Summary: Total=" << cases.size()
            << " Passed=" << passed << " Failed=" << failed
            << " Duration=" << totalMs << "ms\n";
  return (failed == 0) ? 0 : 1;
}
