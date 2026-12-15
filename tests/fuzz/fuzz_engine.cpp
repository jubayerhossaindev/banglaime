#include "ImeEngine.h"

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  suborno::engine::ImeEngine engine;
  engine.ConvertString(std::string(reinterpret_cast<const char *>(data), size));
  return 0;
}