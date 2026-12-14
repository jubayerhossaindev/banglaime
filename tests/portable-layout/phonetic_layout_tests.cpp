// SPDX-License-Identifier: GPL-3.0-or-later

#include <string>

bool getAutoCorrect(const std::string& input, std::string& output);

#include "AvroPhonetic.hpp"
#include "BornoPhonetic.hpp"

#include <iostream>
#include <string>

bool getAutoCorrect(const std::string& input, std::string& output) {
  output = input;
  return false;
}

std::string fixInput(const std::string& input) {
  return input;
}

namespace {
bool ExpectEqual(const char* layout,
                 const std::string& input,
                 const std::string& expected,
                 const std::string& actual) {
  if (actual == expected) return true;

  std::cerr << layout << " input '" << input << "': expected '" << expected
            << "', got '" << actual << "'.\n";
  return false;
}
}  // namespace

int main() {
  bool passed = true;
  bornoPhonetic borno;
  AvroPhonetic avro;

  passed &= ExpectEqual("Borno", "ami", "আমি", borno.Convert("ami"));
  passed &= ExpectEqual("Borno", "k", "ক", borno.Convert("k"));
  passed &= ExpectEqual("Borno", "bangla", "বাংলা", borno.Convert("bangla"));
  passed &= ExpectEqual("Borno UTF-8 kar replacement", "াি", "াই",
                        RemoveConsecutiveKarSigns("াি"));
  passed &= ExpectEqual("Avro", "ami", "আমি", avro.Convert("ami"));
  passed &= ExpectEqual("Avro", "kh", "খ", avro.Convert("kh"));
  passed &= ExpectEqual("Avro", "amar", "আমার", avro.Convert("amar"));
  return passed ? 0 : 1;
}
