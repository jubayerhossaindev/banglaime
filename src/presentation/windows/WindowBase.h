#pragma once

#ifdef _WIN32
#include <windows.h>
#endif

namespace suborno::presentation {
class WindowBase {
public:
  virtual ~WindowBase() = default;
  virtual bool Create() = 0;
  virtual void Destroy() = 0;
};
} // namespace suborno::presentation
