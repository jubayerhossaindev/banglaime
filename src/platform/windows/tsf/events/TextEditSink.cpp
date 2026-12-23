// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
#include <msctf.h>

namespace suborno::tsf::events {
bool IsValidEditRecord(ITfEditRecord *record) noexcept {
  return record != nullptr;
}
} // namespace suborno::tsf::events
