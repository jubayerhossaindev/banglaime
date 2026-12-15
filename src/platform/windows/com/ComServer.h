#pragma once

#ifdef _WIN32
#include <objbase.h>
#endif

namespace suborno::com {
inline long AddRefCount(long &count) noexcept {
  return ++count;
}
inline long ReleaseCount(long &count) noexcept {
  return --count;
}
} // namespace suborno::com