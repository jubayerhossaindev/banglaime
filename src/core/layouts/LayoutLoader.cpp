// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "LayoutLoader.h"

#include <filesystem>
#include <system_error>

namespace suborno::engine {

bool LayoutLoader::Exists(const std::string &path) noexcept {
  std::error_code error;
  return std::filesystem::exists(std::filesystem::path(path), error);
}

} // namespace suborno::engine
