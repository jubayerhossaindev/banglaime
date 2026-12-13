// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
#pragma once

#include <windows.h>
#include <msctf.h>
#include "../engine/Types.h"

namespace suborno::tsf {

struct ActiveInputProfile {
  TF_INPUTPROCESSORPROFILE profile{};
  bool valid = false;
};

HRESULT CaptureActiveInputProfile(ActiveInputProfile& snapshot) noexcept;
HRESULT RestoreActiveInputProfile(const ActiveInputProfile& snapshot) noexcept;

// Activates a registered layout for every thread in the current desktop.
// Failed same-profile transitions restore the exact profile they deactivated.
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout) noexcept;

}  // namespace suborno::tsf
