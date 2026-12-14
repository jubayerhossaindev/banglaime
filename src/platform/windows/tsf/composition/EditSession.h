#pragma once

#ifdef _WIN32
#include <msctf.h>
#endif

namespace suborno::tsf {
class EditSession {
public:
  virtual ~EditSession() = default;
};
} // namespace suborno::tsf