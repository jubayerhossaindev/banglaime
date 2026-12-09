// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived in part from BornoTSF (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace suborno::engine {

enum class LayoutId : uint32_t {
  BornoPhonetic = 1,
  Khipro = 2,
  AvroPhonetic = 3,
  National = 5,
  Probhat = 6,
};

enum class TypingStyle : uint32_t {
  Normal = 0,       // Modern Unicode post-base kar order
  Traditional = 1,  // Pre-base kar reordering (ি, ে, ৈ typed before consonant)
};

struct SettingsState {
  LayoutId currentLayout = LayoutId::BornoPhonetic;
  TypingStyle typingStyle = TypingStyle::Normal;
  bool phoneticAutoCorrect = true;
  bool imeEnabled = true;
  std::vector<LayoutId> enabledLayouts = {
      LayoutId::BornoPhonetic,
      LayoutId::AvroPhonetic,
      LayoutId::Khipro,
      LayoutId::National,
      LayoutId::Probhat,
  };
};

struct CompositionUpdate {
  bool handled = false;
  bool composing = false;
  std::string rawKeysUtf8;
  std::string composedUtf8;
  std::string committedUtf8;
  std::vector<std::string> candidatesUtf8;
};

inline const char* LayoutDisplayName(LayoutId id) noexcept {
  switch (id) {
    case LayoutId::BornoPhonetic: return "Borno Phonetic";
    case LayoutId::AvroPhonetic:  return "Avro Phonetic";
    case LayoutId::Khipro:        return "Khipro";
    case LayoutId::National:      return "National (Jatiyo)";
    case LayoutId::Probhat:       return "Probhat";
    default:                      return "Borno Phonetic";
  }
}

inline bool IsPhoneticLayout(LayoutId id) noexcept {
  return id == LayoutId::BornoPhonetic || id == LayoutId::AvroPhonetic;
}

}  // namespace suborno::engine
