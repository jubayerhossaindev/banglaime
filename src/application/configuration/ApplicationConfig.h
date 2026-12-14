#pragma once
#pragma once

#include "../../core/common/Types.h"

namespace suborno::app {
struct ApplicationConfig {
  engine::SettingsState engineSettings;
  bool autoStart = false;
  bool showCandidateWindow = true;
};
} // namespace suborno::app
