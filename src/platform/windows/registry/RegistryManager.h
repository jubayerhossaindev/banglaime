#pragma once

#include "RegKey.h"
#include <string>

namespace suborno::tsf {
class RegistryManager {
public:
  static bool IsRegistered();
  static bool RegisterProfile();
  static bool UnregisterProfile();
};
} // namespace suborno::tsf