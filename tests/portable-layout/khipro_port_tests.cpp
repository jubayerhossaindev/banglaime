// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors

#include "KhiproEngine.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {
bool ExpectEqual(const std::string &input, const std::string &expected,
                 const suborno::engine::KhiproEngine &engine) {
  const std::string actual = engine.Convert(input);
  if (actual == expected) {
    return true;
  }

  std::cerr << "Khipro input '" << input << "': expected '" << expected << "', got '" << actual
            << "'.\n";
  return false;
}
} // namespace

int main(int argc, char *const *argv) {
  if (argc != 2) {
    std::cerr << "Usage: khipro_port_tests <path-to-bn-khipro.mim>\n";
    return 2;
  }

  std::ifstream specFile(argv[1], std::ios::binary);
  if (!specFile) {
    std::cerr << "Could not open Khipro MIM specification: " << argv[1] << '\n';
    return 2;
  }

  const std::string spec(std::istreambuf_iterator<char>(specFile), {});
  suborno::engine::KhiproEngine engine;
  if (!engine.LoadFromSpec(spec)) {
    std::cerr << "Could not load Khipro MIM specification\n";
    return 2;
  }
  bool passed = true;
  passed &= ExpectEqual("k", "ক", engine);
  passed &= ExpectEqual("kh", "খ", engine);
  passed &= ExpectEqual("a", "আ", engine);
  passed &= ExpectEqual("o", "অ", engine);
  passed &= ExpectEqual("বাংলা", "বাংলা", engine);
  return passed ? 0 : 1;
}
