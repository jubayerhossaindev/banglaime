// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF BornoPhonetic.hpp (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Dictionary.h"

namespace suborno::engine {

class BornoPhonetic {
 public:
  BornoPhonetic();

  std::string Convert(std::string_view input,
                      const AutoCorrectDictionary* dict = nullptr,
                      bool autoCorrectEnabled = true) const;

 private:
  std::string Parse(std::string_view input,
                    const AutoCorrectDictionary* dict,
                    bool autoCorrectEnabled) const;
  std::string ParseSegment(std::string_view input) const;
  std::vector<std::string> Tokenize(std::string_view text) const;
  std::string CaseHandle(std::string_view in) const;

  void InitMaps();
  void InitializeGlobalKeys();

  std::unordered_map<std::string, std::string> initial_map_;
  std::unordered_map<std::string, std::string> after_vowel_map_;
  std::unordered_map<std::string, std::string> vowel_signs_map_;
  std::unordered_map<std::string, std::string> consonants_map_;
  std::unordered_map<std::string, std::string> conjuncts_map_;
  std::unordered_map<std::string, std::string> diacritics_map_;
  std::unordered_map<std::string, std::string> punctuations_map_;
  std::unordered_map<std::string, std::string> phola_map_;
  std::unordered_map<std::string, std::string> reph_map_;
  std::unordered_map<std::string, std::string> digits_map_;
  std::unordered_map<std::string, std::string> symbol_map_;
  std::set<std::string, std::less<>> global_keys_set_;
  size_t max_token_length_ = 0;
};

}  // namespace suborno::engine
