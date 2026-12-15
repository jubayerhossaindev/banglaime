#pragma once

#ifdef _WIN32
#include <windows.h>
#endif

namespace suborno::com {
inline bool Failed(long result) noexcept {
  return result < 0;
}
} // namespace suborno::com