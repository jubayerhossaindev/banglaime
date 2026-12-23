// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// BUG-033: this regression test exercises the production engine
// (suborno::engine::BornoPhonetic / AvroPhonetic from suborno_engine),
// not the former header-only copies under resources/layouts/phonetic/.

#include "AvroPhonetic.h"
#include "BornoPhonetic.h"
#include "Unicode.h"

#include <iostream>
#include <string>

namespace {
bool ExpectEqual(const char *layout, const std::string &input, const std::string &expected,
                 const std::string &actual) {
  if (actual == expected) {
    return true;
  }

  std::cerr << layout << " input '" << input << "': expected '" << expected << "', got '" << actual
            << "'.\n";
  return false;
}
} // namespace

int main() {
  bool passed = true;

  passed &= ExpectEqual("Borno", "ami", "আমি", suborno::engine::BornoPhonetic::Convert("ami"));
  passed &= ExpectEqual("Borno", "k", "ক", suborno::engine::BornoPhonetic::Convert("k"));
  passed &=
      ExpectEqual("Borno", "bangla", "বাংলা", suborno::engine::BornoPhonetic::Convert("bangla"));
  passed &= ExpectEqual("Borno UTF-8 kar replacement", "াি", "াই",
                        suborno::engine::unicode::NormalizeConsecutiveKarsUtf8("াি"));
  passed &= ExpectEqual("Avro", "ami", "আমি", suborno::engine::AvroPhonetic::Convert("ami"));
  passed &= ExpectEqual("Avro", "kh", "খ", suborno::engine::AvroPhonetic::Convert("kh"));
  passed &= ExpectEqual("Avro", "amar", "আমার", suborno::engine::AvroPhonetic::Convert("amar"));
  return passed ? 0 : 1;
}
