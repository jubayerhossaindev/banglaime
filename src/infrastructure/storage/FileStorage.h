#pragma once

#include <fstream>
#include <string>

namespace suborno::infrastructure {
inline bool FileExists(const std::string &path) {
  std::ifstream input(path, std::ios::binary);
  return input.good();
}
} // namespace suborno::infrastructure
