#pragma once

#include "Types.h"
#include <string>

namespace suborno::engine {

inline const char *LayoutName(LayoutId layout) {
  switch (layout) {
  case LayoutId::AvroPhonetic:
    return "Avro Phonetic";
  case LayoutId::BornoPhonetic:
    return "Borno Phonetic";
  case LayoutId::Khipro:
    return "Khipro";
  case LayoutId::National:
    return "Jatiyo";
  case LayoutId::Probhat:
    return "Probhat";
  }
  return "Unknown";
}

} // namespace suborno::engine