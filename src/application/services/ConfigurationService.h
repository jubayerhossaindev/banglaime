#pragma once

#include <string>
#include <utility>

namespace suborno::app {
class ConfigurationService {
public:
  const std::string &ConfigPath() const noexcept {
    return path_;
  }
  void SetConfigPath(std::string path) {
    path_ = std::move(path);
  }

private:
  std::string path_;
};
} // namespace suborno::app
