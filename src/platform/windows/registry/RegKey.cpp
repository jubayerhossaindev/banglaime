// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF RegKey (Copyright (C) 2026 Jayed Ahsan Saad)

#include "RegKey.h"

#include <vector>

namespace suborno::tsf {

LONG RegKey::Create(HKEY parent, const wchar_t *subKey, REGSAM samDesired) {
  HKEY newKey = nullptr;
  const LONG res = RegCreateKeyExW(parent, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE, samDesired,
                                   nullptr, &newKey, nullptr);
  if (res == ERROR_SUCCESS) {
    Close();
    key_ = newKey;
  }
  return res;
}

LONG RegKey::Open(HKEY parent, const wchar_t *subKey, REGSAM samDesired) {
  HKEY newKey = nullptr;
  const LONG res = RegOpenKeyExW(parent, subKey, 0, samDesired, &newKey);
  if (res == ERROR_SUCCESS) {
    Close();
    key_ = newKey;
  }
  return res;
}

LONG RegKey::Close() {
  LONG res = ERROR_SUCCESS;
  if (key_ != nullptr) {
    res = RegCloseKey(key_);
    key_ = nullptr;
  }
  return res;
}

LONG RegKey::QueryString(const wchar_t *valueName, std::wstring &outValue) const {
  if (!key_)
    return ERROR_INVALID_HANDLE;
  DWORD type = REG_NONE;
  DWORD bytes = 0;
  LONG res = RegQueryValueExW(key_, valueName, nullptr, &type, nullptr, &bytes);
  if (res != ERROR_SUCCESS)
    return res;
  if (type != REG_SZ && type != REG_EXPAND_SZ)
    return ERROR_INVALID_DATA;
  if (bytes == 0) {
    outValue.clear();
    return ERROR_SUCCESS;
  }
  std::vector<wchar_t> buf((bytes / sizeof(wchar_t)) + 1, L'\0');
  res = RegQueryValueExW(key_, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()),
                         &bytes);
  if (res != ERROR_SUCCESS)
    return res;
  outValue.assign(buf.data());
  return ERROR_SUCCESS;
}

LONG RegKey::SetString(const wchar_t *valueName, const std::wstring &value, DWORD type) const {
  if (!key_)
    return ERROR_INVALID_HANDLE;
  const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
  return RegSetValueExW(key_, valueName, 0, type, reinterpret_cast<const BYTE *>(value.c_str()),
                        bytes);
}

LONG RegKey::QueryDword(const wchar_t *valueName, DWORD &outValue) const {
  if (!key_)
    return ERROR_INVALID_HANDLE;
  DWORD type = REG_NONE;
  DWORD bytes = sizeof(DWORD);
  const LONG res = RegQueryValueExW(key_, valueName, nullptr, &type,
                                    reinterpret_cast<LPBYTE>(&outValue), &bytes);
  if (res != ERROR_SUCCESS)
    return res;
  if (type != REG_DWORD || bytes != sizeof(DWORD))
    return ERROR_INVALID_DATA;
  return ERROR_SUCCESS;
}

LONG RegKey::SetDword(const wchar_t *valueName, DWORD value) const {
  if (!key_)
    return ERROR_INVALID_HANDLE;
  return RegSetValueExW(key_, valueName, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value),
                        sizeof(DWORD));
}

LONG RegKey::RecurseDeleteKey(HKEY parent, const wchar_t *subKey) {
  RegKey key;
  LONG res = key.Open(parent, subKey, KEY_READ | KEY_WRITE);
  if (res == ERROR_FILE_NOT_FOUND)
    return ERROR_SUCCESS;
  if (res != ERROR_SUCCESS)
    return res;

  wchar_t child[256] = {};
  DWORD childLen = ARRAYSIZE(child);
  while (RegEnumKeyExW(key.Get(), 0, child, &childLen, nullptr, nullptr, nullptr, nullptr) ==
         ERROR_SUCCESS) {
    child[ARRAYSIZE(child) - 1] = L'\0';
    res = RecurseDeleteKey(key.Get(), child);
    if (res != ERROR_SUCCESS)
      return res;
    childLen = ARRAYSIZE(child);
  }
  key.Close();
  return RegDeleteKeyW(parent, subKey);
}

} // namespace suborno::tsf
