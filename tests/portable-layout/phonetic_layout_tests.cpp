// SPDX-License-Identifier: GPL-3.0-or-later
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
  if (actual == expected)
    return true;

  std::cerr << layout << " input '" << input << "': expected '" << expected << "', got '" << actual
            << "'.\n";
  return false;
}
} // namespace

int main() {
  bool passed = true;
  const suborno::engine::BornoPhonetic borno;
  const suborno::engine::AvroPhonetic avro;

  passed &= ExpectEqual("Borno", "ami", "আমি", borno.Convert("ami"));
  passed &= ExpectEqual("Borno", "k", "ক", borno.Convert("k"));
  passed &= ExpectEqual("Borno", "bangla", "বাংলা", borno.Convert("bangla"));
  passed &= ExpectEqual("Borno UTF-8 kar replacement", "াি", "াই",
                        suborno::engine::unicode::NormalizeConsecutiveKarsUtf8("াি"));
  passed &= ExpectEqual("Avro", "ami", "আমি", avro.Convert("ami"));
  passed &= ExpectEqual("Avro", "kh", "খ", avro.Convert("kh"));
  passed &= ExpectEqual("Avro", "amar", "আমার", avro.Convert("amar"));
  return passed ? 0 : 1;
}
