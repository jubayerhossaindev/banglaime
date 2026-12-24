// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace suborno::tsf {

// Owns a single open registry key handle and closes it on destruction.
// The handle cannot be copied or transferred to another owner.
class RegKey {
public:
  RegKey() = default;
  ~RegKey();

  RegKey(const RegKey &) = delete;
  RegKey &operator=(const RegKey &) = delete;

  [[nodiscard]] bool IsOpen() const noexcept;
  [[nodiscard]] HKEY Get() const noexcept;

  LONG Create(HKEY parent, const wchar_t *subKey, REGSAM samDesired = KEY_READ | KEY_WRITE);
  LONG Open(HKEY parent, const wchar_t *subKey, REGSAM samDesired = KEY_READ);
  LONG Close();

  LONG QueryString(const wchar_t *valueName, std::wstring &outValue) const;
  LONG SetString(const wchar_t *valueName, const std::wstring &value, DWORD type = REG_SZ) const;
  LONG QueryDword(const wchar_t *valueName, DWORD &outValue) const;
  LONG SetDword(const wchar_t *valueName, DWORD value) const;
  // REG_BINARY as one value: a packed multi-field record (pending
  // English choice) is written and read as a single registry value, so
  // no reader can observe half of one record and half of the next.
  LONG QueryBinary(const wchar_t *valueName, std::vector<unsigned char> &outValue) const;
  LONG SetBinary(const wchar_t *valueName, const std::vector<unsigned char> &value) const;

  static LONG RecurseDeleteKey(HKEY parent, const wchar_t *subKey);

private:
  HKEY handle_ = nullptr;
};

} // namespace suborno::tsf
