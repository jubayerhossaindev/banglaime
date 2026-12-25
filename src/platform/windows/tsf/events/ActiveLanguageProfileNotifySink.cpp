// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include <msctf.h>

namespace suborno::tsf::events {
bool ValidateProfileChange(REFCLSID, REFGUID) noexcept {
  return true;
}
} // namespace suborno::tsf::events
