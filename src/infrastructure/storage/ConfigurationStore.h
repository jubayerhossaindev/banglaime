#pragma once

#include <string>
#include <utility>

namespace suborno::infrastructure {
class ConfigurationStore {
public:
  explicit ConfigurationStore(std::string path) : path_(std::move(path)) {}
  const std::string &Path() const noexcept {
    return path_;
  }

private:
  std::string path_;
};
} // namespace suborno::infrastructure
