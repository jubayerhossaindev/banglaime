// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF RegKey (Copyright (C) 2026 Jayed Ahsan Saad)

#pragma once

#include <string>
#include <windows.h>

namespace suborno::tsf {

class RegKey {
public:
  RegKey() = default;
  ~RegKey() {
    Close();
  }

  RegKey(const RegKey &) = delete;
  RegKey &operator=(const RegKey &) = delete;

  HKEY Get() const noexcept {
    return key_;
  }
  bool IsOpen() const noexcept {
    return key_ != nullptr;
  }

  LONG Create(HKEY parent, const wchar_t *subKey, REGSAM samDesired = KEY_READ | KEY_WRITE);
  LONG Open(HKEY parent, const wchar_t *subKey, REGSAM samDesired = KEY_READ);
  LONG Close();

  LONG QueryString(const wchar_t *valueName, std::wstring &outValue) const;
  LONG SetString(const wchar_t *valueName, const std::wstring &value, DWORD type = REG_SZ) const;
  LONG QueryDword(const wchar_t *valueName, DWORD &outValue) const;
  LONG SetDword(const wchar_t *valueName, DWORD value) const;

  static LONG RecurseDeleteKey(HKEY parent, const wchar_t *subKey);

private:
  HKEY key_ = nullptr;
};

} // namespace suborno::tsf
