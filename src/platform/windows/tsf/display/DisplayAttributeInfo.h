#pragma once

#include <string>

namespace suborno::tsf {
class DisplayAttributeInfo {
public:
  virtual ~DisplayAttributeInfo() = default;
  virtual const std::string &Name() const noexcept = 0;
};
} // namespace suborno::tsf