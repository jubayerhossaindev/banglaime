// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
#pragma once
#include <windows.h>
#include "../engine/Types.h"
namespace suborno::tsf {
// Activates a registered layout for every thread in the current desktop.
HRESULT ActivateLayoutProfile(suborno::engine::LayoutId layout) noexcept;
}  // namespace suborno::tsf
