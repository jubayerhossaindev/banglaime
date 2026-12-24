// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "RegKey.h"

#include <cstddef>
#include <utility>
#include <vector>

namespace suborno::tsf {

RegKey::~RegKey() {
  if (handle_ != nullptr) {
    RegCloseKey(handle_);
  }
}

bool RegKey::IsOpen() const noexcept {
  return handle_ != nullptr;
}

HKEY RegKey::Get() const noexcept {
  return handle_;
}

LONG RegKey::Create(HKEY parent, const wchar_t *subKey, REGSAM samDesired) {
  HKEY created = nullptr;
  const LONG result = RegCreateKeyExW(parent, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                      samDesired, nullptr, &created, nullptr);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (handle_ != nullptr) {
    RegCloseKey(handle_);
  }
  handle_ = created;
  return ERROR_SUCCESS;
}

LONG RegKey::Open(HKEY parent, const wchar_t *subKey, REGSAM samDesired) {
  HKEY opened = nullptr;
  const LONG result = RegOpenKeyExW(parent, subKey, 0, samDesired, &opened);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (handle_ != nullptr) {
    RegCloseKey(handle_);
  }
  handle_ = opened;
  return ERROR_SUCCESS;
}

LONG RegKey::Close() {
  if (handle_ == nullptr) {
    return ERROR_SUCCESS;
  }
  const HKEY closing = handle_;
  handle_ = nullptr;
  return RegCloseKey(closing);
}

LONG RegKey::QueryString(const wchar_t *valueName, std::wstring &outValue) const {
  if (handle_ == nullptr) {
    return ERROR_INVALID_HANDLE;
  }

  DWORD type = 0;
  DWORD byteCount = 0;
  LONG result = RegQueryValueExW(handle_, valueName, nullptr, &type, nullptr, &byteCount);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (type != REG_SZ && type != REG_EXPAND_SZ) {
    return ERROR_INVALID_DATA;
  }
  if (byteCount == 0) {
    outValue.clear();
    return ERROR_SUCCESS;
  }

  std::vector<unsigned char> buffer(byteCount);
  DWORD actualBytes = byteCount;
  result = RegQueryValueExW(handle_, valueName, nullptr, &type, buffer.data(), &actualBytes);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (type != REG_SZ && type != REG_EXPAND_SZ) {
    return ERROR_INVALID_DATA;
  }

  const std::size_t charCount = actualBytes / sizeof(wchar_t);
  const auto *chars = reinterpret_cast<const wchar_t *>(buffer.data());
  std::wstring value(chars, charCount);
  const std::size_t terminator = value.find(L'\0');
  if (terminator != std::wstring::npos) {
    value.resize(terminator);
  }
  outValue = std::move(value);
  return ERROR_SUCCESS;
}

LONG RegKey::SetString(const wchar_t *valueName, const std::wstring &value, DWORD type) const {
  if (handle_ == nullptr) {
    return ERROR_INVALID_HANDLE;
  }
  const auto byteCount = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
  const auto *bytes = reinterpret_cast<const unsigned char *>(value.c_str());
  return RegSetValueExW(handle_, valueName, 0, type, bytes, byteCount);
}

LONG RegKey::QueryDword(const wchar_t *valueName, DWORD &outValue) const {
  if (handle_ == nullptr) {
    return ERROR_INVALID_HANDLE;
  }
  DWORD type = 0;
  DWORD byteCount = sizeof(DWORD);
  const LONG result = RegQueryValueExW(handle_, valueName, nullptr, &type,
                                       reinterpret_cast<unsigned char *>(&outValue), &byteCount);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (type != REG_DWORD || byteCount != sizeof(DWORD)) {
    return ERROR_INVALID_DATA;
  }
  return ERROR_SUCCESS;
}

LONG RegKey::SetDword(const wchar_t *valueName, DWORD value) const {
  if (handle_ == nullptr) {
    return ERROR_INVALID_HANDLE;
  }
  return RegSetValueExW(handle_, valueName, 0, REG_DWORD,
                        reinterpret_cast<const unsigned char *>(&value), sizeof(value));
}

LONG RegKey::QueryBinary(const wchar_t *valueName, std::vector<unsigned char> &outValue) const {
  if (handle_ == nullptr) {
    return ERROR_INVALID_HANDLE;
  }
  DWORD type = 0;
  DWORD byteCount = 0;
  LONG result = RegQueryValueExW(handle_, valueName, nullptr, &type, nullptr, &byteCount);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (type != REG_BINARY) {
    return ERROR_INVALID_DATA;
  }
  std::vector<unsigned char> buffer(byteCount);
  DWORD actualBytes = byteCount;
  result = RegQueryValueExW(handle_, valueName, nullptr, &type,
                            buffer.empty() ? nullptr : buffer.data(), &actualBytes);
  if (result != ERROR_SUCCESS) {
    return result;
  }
  if (type != REG_BINARY) {
    return ERROR_INVALID_DATA;
  }
  buffer.resize(actualBytes);
  outValue = std::move(buffer);
  return ERROR_SUCCESS;
}

LONG RegKey::SetBinary(const wchar_t *valueName, const std::vector<unsigned char> &value) const {
  if (handle_ == nullptr) {
    return ERROR_INVALID_HANDLE;
  }
  return RegSetValueExW(handle_, valueName, 0, REG_BINARY, value.empty() ? nullptr : value.data(),
                        static_cast<DWORD>(value.size()));
}

LONG RegKey::RecurseDeleteKey(HKEY parent, const wchar_t *subKey) {
  RegKey target;
  const LONG openResult = target.Open(parent, subKey, KEY_READ | KEY_WRITE);
  if (openResult != ERROR_SUCCESS) {
    return openResult == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : openResult;
  }

  // Repeatedly take the first remaining child so deletions do not disturb
  // the enumeration position. A listing failure other than "no more items"
  // is not reported on its own; the deletion attempt below decides.
  for (;;) {
    wchar_t childName[256];
    DWORD childNameLength = static_cast<DWORD>(sizeof(childName) / sizeof(childName[0]));
    const LONG enumResult = RegEnumKeyExW(target.Get(), 0, childName, &childNameLength, nullptr,
                                          nullptr, nullptr, nullptr);
    if (enumResult != ERROR_SUCCESS) {
      break;
    }
    const LONG deleteResult = RecurseDeleteKey(target.Get(), childName);
    if (deleteResult != ERROR_SUCCESS) {
      return deleteResult;
    }
  }

  target.Close();
  return RegDeleteKeyW(parent, subKey);
}

} // namespace suborno::tsf
