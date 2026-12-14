#pragma once

#include <string>
#include <unordered_map>

namespace suborno::infrastructure {
class DictionaryLoader {
public:
  static bool LoadJsonMap(const std::string &path,
                          std::unordered_map<std::string, std::string> &result);
};
} // namespace suborno::infrastructure