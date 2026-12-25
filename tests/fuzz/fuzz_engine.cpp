// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ImeEngine.h"

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const suborno::engine::ImeEngine engine;
  engine.ConvertString(std::string(reinterpret_cast<const char *>(data), size));
  return 0;
}
