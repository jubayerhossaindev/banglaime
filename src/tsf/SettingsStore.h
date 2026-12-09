// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "../engine/Types.h"

namespace suborno::tsf {

class SettingsStore {
 public:
  static suborno::engine::SettingsState Load();
  static bool Save(const suborno::engine::SettingsState& state);
  static void NotifySettingsChanged();
};

}  // namespace suborno::tsf
