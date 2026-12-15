#include "DictionaryLoader.h"

#include <fstream>

namespace suborno::infrastructure {
bool DictionaryLoader::LoadJsonMap(const std::string &path,
                                   std::unordered_map<std::string, std::string> &result) {
  std::ifstream input(path);
  if (!input)
    return false;
  result.clear();
  std::string key;
  std::string value;
  char ch = 0;
  bool inKey = false;
  bool escape = false;
  std::string *current = nullptr;
  while (input.get(ch)) {
    if (escape) {
      if (current)
        current->push_back(ch);
      escape = false;
      continue;
    }
    if (ch == '\\') {
      escape = true;
      continue;
    }
    if (ch == '"') {
      if (current == &key) {
        key.clear();
        current = nullptr;
      } else if (current == nullptr) {
        key.clear();
        current = &key;
      } else if (current == &value) {
        result[key] = value;
        current = nullptr;
      }
    } else if (current) {
      current->push_back(ch);
    }
  }
  return true;
}
} // namespace suborno::infrastructure