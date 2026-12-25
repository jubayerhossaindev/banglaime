// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Full custom native installer engine. This file is the product's own
// install/upgrade/uninstall implementation: embedded payload, file
// transaction, registry, shortcuts, font, association and TSF
// registration. It uses only C++23 and Windows system APIs.

#include "InstallerEngine.h"

#include "PayloadArchive.h"

#include <aclapi.h>
#include <sddl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

namespace suborno::installer {

std::wstring RecordedInstallDirectory();

namespace {

namespace fs = std::filesystem;
namespace payload = suborno::installer_payload;

constexpr wchar_t kClsid[] = L"{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}";
constexpr wchar_t kProfileGuid[] = L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}";
constexpr wchar_t kUninstallRoot[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
constexpr wchar_t kClassesRoot[] = L"Software\\Classes\\";
constexpr wchar_t kProgId[] = L"Suborno.BinaryDictionary";

fs::path SetupDataDirectory();

std::wstring Utf8ToWide(const std::string &text) {
  if (text.empty()) {
    return {};
  }
  const int size =
      MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  if (size <= 0) {
    return {};
  }
  std::wstring result(static_cast<std::size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
  return result;
}

std::string WideToUtf8(const std::wstring &text) {
  if (text.empty()) {
    return {};
  }
  const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                       nullptr, 0, nullptr, nullptr);
  if (size <= 0) {
    return {};
  }
  std::string result(static_cast<std::size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size,
                      nullptr, nullptr);
  return result;
}

std::wstring Lower(std::wstring text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
  return text;
}

bool EqualInsensitive(const std::wstring &left, const std::wstring &right) {
  return _wcsicmp(left.c_str(), right.c_str()) == 0;
}

std::wstring TrimTrailingSeparators(std::wstring path) {
  while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) {
    path.pop_back();
  }
  return path;
}

std::wstring CanonicalPath(const std::wstring &path) {
  if (path.empty()) {
    return {};
  }
  std::vector<wchar_t> buffer(32768);
  const DWORD length =
      GetFullPathNameW(path.c_str(), static_cast<DWORD>(buffer.size()), buffer.data(), nullptr);
  if (length == 0 || length >= buffer.size()) {
    return TrimTrailingSeparators(path);
  }
  return TrimTrailingSeparators(std::wstring(buffer.data(), length));
}

bool IsPathWithin(const std::wstring &path, const std::wstring &root) {
  const std::wstring canonicalPath = Lower(CanonicalPath(path));
  const std::wstring canonicalRoot = Lower(CanonicalPath(root));
  return canonicalPath == canonicalRoot ||
         (canonicalPath.size() > canonicalRoot.size() && canonicalPath.starts_with(canonicalRoot) &&
          canonicalPath[canonicalRoot.size()] == L'\\');
}

std::wstring EnvironmentValue(const wchar_t *name) {
  std::vector<wchar_t> buffer(32768);
  const DWORD length =
      GetEnvironmentVariableW(name, buffer.data(), static_cast<DWORD>(buffer.size()));
  if (length == 0 || length >= buffer.size()) {
    return {};
  }
  return std::wstring(buffer.data(), length);
}

std::wstring KnownFolder(REFKNOWNFOLDERID folderId) {
  PWSTR raw = nullptr;
  if (FAILED(SHGetKnownFolderPath(folderId, KF_FLAG_DEFAULT, nullptr, &raw)) || raw == nullptr) {
    return {};
  }
  std::wstring result = raw;
  CoTaskMemFree(raw);
  return result;
}

std::wstring NewGuidText() {
  GUID guid{};
  if (FAILED(CoCreateGuid(&guid))) {
    const auto tick = GetTickCount64();
    return L"fallback-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(tick);
  }
  std::array<wchar_t, 64> buffer{};
  if (StringFromGUID2(guid, buffer.data(), static_cast<int>(buffer.size())) == 0) {
    return L"fallback-" + std::to_wstring(GetCurrentProcessId());
  }
  std::wstring result = buffer.data();
  std::erase(result, L'{');
  std::erase(result, L'}');
  return result;
}

bool IsGuidText(const std::wstring &text) {
  if (text.size() != 36) {
    return false;
  }
  for (std::size_t i = 0; i < text.size(); ++i) {
    const bool hyphen = i == 8 || i == 13 || i == 18 || i == 23;
    if (hyphen != (text[i] == L'-')) {
      return false;
    }
    if (!hyphen && !iswxdigit(text[i])) {
      return false;
    }
  }
  return true;
}

bool FileExists(const fs::path &path) {
  std::error_code error;
  return fs::is_regular_file(path, error);
}

bool DirectoryExists(const fs::path &path) {
  std::error_code error;
  return fs::is_directory(path, error);
}

bool IsReparsePoint(const fs::path &path) {
  const DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

bool EnsureDirectory(const fs::path &path) {
  std::error_code error;
  fs::create_directories(path, error);
  return !error && DirectoryExists(path) && !IsReparsePoint(path);
}

bool EnsureProtectedDirectory(const fs::path &path) {
  if (IsReparsePoint(path)) {
    return false;
  }
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
          L"D:P(A;;GA;;;BA)(A;;GA;;;SY)(A;;GRGX;;;BU)", SDDL_REVISION_1, &descriptor, nullptr)) {
    return false;
  }
  bool ok = false;
  if (!DirectoryExists(path)) {
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    const BOOL created = CreateDirectoryW(path.c_str(), &attributes);
    const DWORD error = GetLastError();
    ok = created != FALSE || error == ERROR_ALREADY_EXISTS;
  }
  if (ok || DirectoryExists(path)) {
    // A pre-created ProgramData directory is not trusted. Re-apply the
    // protected DACL in the elevated worker and fail closed if an
    // existing user-owned directory cannot be hardened; otherwise a
    // standard user could replace the staged DLL/helper before the
    // elevated phase executes or registers it.
    PACL dacl = nullptr;
    BOOL daclPresent = FALSE;
    BOOL daclDefaulted = FALSE;
    ok = GetSecurityDescriptorDacl(descriptor, &daclPresent, &dacl, &daclDefaulted) != FALSE &&
         daclPresent != FALSE && dacl != nullptr &&
         SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
                               DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                               nullptr, nullptr, dacl, nullptr) == ERROR_SUCCESS;
  }
  LocalFree(descriptor);
  return ok && DirectoryExists(path) && !IsReparsePoint(path);
}

bool ReadFileBytes(const fs::path &path, std::vector<std::uint8_t> &data) {
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  if (!input) {
    return false;
  }
  const std::streamoff size = input.tellg();
  if (size < 0) {
    return false;
  }
  data.resize(static_cast<std::size_t>(size));
  input.seekg(0, std::ios::beg);
  return size == 0 || static_cast<bool>(input.read(reinterpret_cast<char *>(data.data()), size));
}

bool WriteFileBytes(const fs::path &path, std::span<const std::uint8_t> data) {
  if (!EnsureDirectory(path.parent_path())) {
    return false;
  }
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  return output && (data.empty() ||
                    static_cast<bool>(output.write(reinterpret_cast<const char *>(data.data()),
                                                   static_cast<std::streamsize>(data.size()))));
}

bool CopyFileVerified(const fs::path &source, const fs::path &destination,
                      const std::array<std::uint8_t, 32> *expectedHash) {
  if (!EnsureDirectory(destination.parent_path())) {
    return false;
  }
  for (int attempt = 0; attempt < 20; ++attempt) {
    if (CopyFileW(source.c_str(), destination.c_str(), TRUE) != FALSE) {
      if (expectedHash == nullptr) {
        return true;
      }
      std::vector<std::uint8_t> copied;
      return ReadFileBytes(destination, copied) && payload::Sha256(copied) == *expectedHash;
    }
    const DWORD error = GetLastError();
    if (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION &&
        error != ERROR_ACCESS_DENIED) {
      return false;
    }
    Sleep(100);
  }
  return false;
}

std::wstring QuoteArgument(const std::wstring &argument) {
  if (argument.find_first_of(L" \t\"") == std::wstring::npos) {
    return argument;
  }
  std::wstring quoted = L"\"";
  std::size_t backslashes = 0;
  for (const wchar_t ch : argument) {
    if (ch == L'\\') {
      ++backslashes;
      continue;
    }
    if (ch == L'"') {
      quoted.append(backslashes * 2U + 1U, L'\\');
      quoted.push_back(ch);
    } else {
      quoted.append(backslashes, L'\\');
      quoted.push_back(ch);
    }
    backslashes = 0;
  }
  quoted.append(backslashes * 2U, L'\\');
  quoted.push_back(L'"');
  return quoted;
}

struct ProcessResult {
  bool started = false;
  bool timedOut = false;
  DWORD exitCode = ERROR_FUNCTION_FAILED;
};

ProcessResult RunProcess(const fs::path &executable, const std::wstring &arguments,
                         DWORD timeoutMs = 120000) {
  ProcessResult result;
  std::wstring command = QuoteArgument(executable.wstring());
  if (!arguments.empty()) {
    command += L" " + arguments;
  }
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  std::vector<wchar_t> systemDirectory(32768);
  const UINT systemLength =
      GetSystemDirectoryW(systemDirectory.data(), static_cast<UINT>(systemDirectory.size()));
  const wchar_t *currentDirectory =
      systemLength > 0 && systemLength < systemDirectory.size() ? systemDirectory.data() : nullptr;
  if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                      nullptr, currentDirectory, &startup, &process)) {
    result.exitCode = GetLastError();
    return result;
  }
  result.started = true;
  const DWORD wait = WaitForSingleObject(process.hProcess, timeoutMs);
  if (wait == WAIT_TIMEOUT) {
    result.timedOut = true;
    TerminateProcess(process.hProcess, ERROR_TIMEOUT);
    WaitForSingleObject(process.hProcess, 5000);
  }
  GetExitCodeProcess(process.hProcess, &result.exitCode);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return result;
}

class Logger {
public:
  Logger(fs::path path, ProgressCallback progress)
      : path_(std::move(path)), progress_(std::move(progress)) {}

  void Log(const std::wstring &message) {
    if (path_.empty()) {
      return;
    }
    EnsureDirectory(path_.parent_path());
    std::ofstream output(path_, std::ios::binary | std::ios::app);
    if (output) {
      const std::string line = WideToUtf8(message) + "\n";
      output.write(line.data(), static_cast<std::streamsize>(line.size()));
    }
  }

  void Progress(int percent, const std::wstring &message) {
    percent = std::clamp(percent, 0, 100);
    Log(L"PROGRESS " + std::to_wstring(percent) + L" " + message);
    if (progress_) {
      progress_(percent, message);
    }
  }

  [[nodiscard]] const fs::path &path() const {
    return path_;
  }

private:
  fs::path path_;
  ProgressCallback progress_;
};

bool ReadRegistryString(HKEY root, const std::wstring &subKey, const std::wstring &valueName,
                        std::wstring &value, REGSAM view = KEY_WOW64_64KEY) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(root, subKey.c_str(), 0, KEY_READ | view, &key) != ERROR_SUCCESS) {
    return false;
  }
  DWORD type = 0;
  DWORD bytes = 0;
  LONG status = RegQueryValueExW(key, valueName.c_str(), nullptr, &type, nullptr, &bytes);
  if (status != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
    RegCloseKey(key);
    return false;
  }
  std::vector<wchar_t> buffer((bytes / sizeof(wchar_t)) + 1U, L'\0');
  status = RegQueryValueExW(key, valueName.c_str(), nullptr, &type,
                            reinterpret_cast<LPBYTE>(buffer.data()), &bytes);
  RegCloseKey(key);
  if (status != ERROR_SUCCESS) {
    return false;
  }
  value = buffer.data();
  return true;
}

bool ReadRegistryDword(HKEY root, const std::wstring &subKey, const std::wstring &valueName,
                       DWORD &value, REGSAM view = KEY_WOW64_64KEY) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(root, subKey.c_str(), 0, KEY_READ | view, &key) != ERROR_SUCCESS) {
    return false;
  }
  DWORD type = 0;
  DWORD bytes = sizeof(value);
  const LONG status = RegQueryValueExW(key, valueName.c_str(), nullptr, &type,
                                       reinterpret_cast<LPBYTE>(&value), &bytes);
  RegCloseKey(key);
  return status == ERROR_SUCCESS && type == REG_DWORD && bytes == sizeof(value);
}

bool WriteRegistryString(HKEY root, const std::wstring &subKey, const std::wstring &valueName,
                         const std::wstring &value, REGSAM view = KEY_WOW64_64KEY) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(root, subKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE | view,
                      nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  const LONG status = RegSetValueExW(key, valueName.c_str(), 0, REG_SZ,
                                     reinterpret_cast<const BYTE *>(value.c_str()),
                                     static_cast<DWORD>((value.size() + 1U) * sizeof(wchar_t)));
  RegCloseKey(key);
  return status == ERROR_SUCCESS;
}

bool WriteRegistryDword(HKEY root, const std::wstring &subKey, const std::wstring &valueName,
                        DWORD value, REGSAM view = KEY_WOW64_64KEY) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(root, subKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE | view,
                      nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  const LONG status = RegSetValueExW(key, valueName.c_str(), 0, REG_DWORD,
                                     reinterpret_cast<const BYTE *>(&value), sizeof(value));
  RegCloseKey(key);
  return status == ERROR_SUCCESS;
}

bool DeleteRegistryValue(HKEY root, const std::wstring &subKey, const std::wstring &valueName,
                         REGSAM view = KEY_WOW64_64KEY) {
  HKEY key = nullptr;
  const LONG open = RegOpenKeyExW(root, subKey.c_str(), 0, KEY_WRITE | view, &key);
  if (open == ERROR_FILE_NOT_FOUND) {
    return true;
  }
  if (open != ERROR_SUCCESS) {
    return false;
  }
  const LONG status = RegDeleteValueW(key, valueName.c_str());
  RegCloseKey(key);
  return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

bool DeleteRegistryTree(HKEY root, const std::wstring &subKey, REGSAM view = KEY_WOW64_64KEY) {
  const LONG status = RegDeleteTreeW(root, subKey.c_str());
  (void)view;
  return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

bool RegistryKeyExists(HKEY root, const std::wstring &subKey, REGSAM view = KEY_WOW64_64KEY) {
  HKEY key = nullptr;
  const LONG status = RegOpenKeyExW(root, subKey.c_str(), 0, KEY_READ | view, &key);
  if (status == ERROR_SUCCESS) {
    RegCloseKey(key);
    return true;
  }
  return false;
}

struct RegistrySnapshot {
  HKEY root = HKEY_LOCAL_MACHINE;
  std::wstring subKey;
  std::wstring valueName;
  bool existed = false;
  bool keyExisted = false;
  DWORD type = REG_NONE;
  std::vector<std::uint8_t> data;
};

RegistrySnapshot CaptureRegistryValue(HKEY root, const std::wstring &subKey,
                                      const std::wstring &valueName) {
  RegistrySnapshot snapshot;
  snapshot.root = root;
  snapshot.subKey = subKey;
  snapshot.valueName = valueName;
  HKEY key = nullptr;
  if (RegOpenKeyExW(root, subKey.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
    return snapshot;
  }
  snapshot.keyExisted = true;
  DWORD bytes = 0;
  LONG status = RegQueryValueExW(key, valueName.c_str(), nullptr, &snapshot.type, nullptr, &bytes);
  if (status == ERROR_SUCCESS) {
    snapshot.data.resize(bytes);
    status = RegQueryValueExW(key, valueName.c_str(), nullptr, &snapshot.type, snapshot.data.data(),
                              &bytes);
    snapshot.existed = status == ERROR_SUCCESS;
  }
  RegCloseKey(key);
  return snapshot;
}

bool RestoreRegistryValue(const RegistrySnapshot &snapshot) {
  if (!snapshot.existed) {
    if (!snapshot.keyExisted) {
      return DeleteRegistryTree(snapshot.root, snapshot.subKey);
    }
    return DeleteRegistryValue(snapshot.root, snapshot.subKey, snapshot.valueName);
  }
  HKEY key = nullptr;
  if (RegCreateKeyExW(snapshot.root, snapshot.subKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                      KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  const LONG status =
      RegSetValueExW(key, snapshot.valueName.c_str(), 0, snapshot.type, snapshot.data.data(),
                     static_cast<DWORD>(snapshot.data.size()));
  RegCloseKey(key);
  return status == ERROR_SUCCESS;
}

std::wstring UninstallKey(bool legacy) {
  return std::wstring(kUninstallRoot) + kAppId + (legacy ? L"_is1" : L"");
}

struct ParsedVersion {
  std::array<int, 4> parts{0, 0, 0, 0};
  bool valid = false;
};

ParsedVersion ParseVersion(const std::wstring &version) {
  ParsedVersion parsed;
  if (version.empty()) {
    return parsed;
  }
  std::size_t start = 0;
  for (std::size_t i = 0; i < parsed.parts.size(); ++i) {
    const std::size_t dot = version.find(L'.', start);
    const std::wstring component =
        version.substr(start, dot == std::wstring::npos ? std::wstring::npos : dot - start);
    if (component.empty() || component.size() > 9 ||
        !std::all_of(component.begin(), component.end(),
                     [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; })) {
      return ParsedVersion{};
    }
    long long value = 0;
    for (const wchar_t ch : component) {
      value = value * 10 + (ch - L'0');
    }
    if (value > 100000000LL) {
      return ParsedVersion{};
    }
    parsed.parts[i] = static_cast<int>(value);
    if (dot == std::wstring::npos) {
      parsed.valid = true;
      return parsed;
    }
    start = dot + 1U;
    if (start >= version.size()) {
      return ParsedVersion{};
    }
  }
  return ParsedVersion{};
}

bool IsWindowsSupported() {
  OSVERSIONINFOEXW info{};
  info.dwOSVersionInfoSize = sizeof(info);
  info.dwMajorVersion = 10;
  info.dwMinorVersion = 0;
  info.dwBuildNumber = 17763;
  DWORDLONG mask = 0;
  VER_SET_CONDITION(mask, VER_MAJORVERSION, VER_GREATER_EQUAL);
  VER_SET_CONDITION(mask, VER_MINORVERSION, VER_GREATER_EQUAL);
  VER_SET_CONDITION(mask, VER_BUILDNUMBER, VER_GREATER_EQUAL);
  return VerifyVersionInfoW(&info, VER_MAJORVERSION | VER_MINORVERSION | VER_BUILDNUMBER, mask) !=
         FALSE;
}

bool IsUserWritableLocation(const std::wstring &path) {
  const std::array<std::wstring, 6> roots = {
      EnvironmentValue(L"USERPROFILE"), EnvironmentValue(L"TEMP"),   EnvironmentValue(L"TMP"),
      EnvironmentValue(L"ProgramData"), EnvironmentValue(L"PUBLIC"), KnownFolder(FOLDERID_Public)};
  for (const std::wstring &root : roots) {
    if (!root.empty() && IsPathWithin(path, root)) {
      return true;
    }
  }
  const std::wstring canonical = CanonicalPath(path);
  return canonical.size() <= 3;
}

bool DirectoryWritableByNonAdmin(const fs::path &path) {
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  PACL dacl = nullptr;
  const DWORD status = GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
                                             DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl,
                                             nullptr, &descriptor);
  if (status != ERROR_SUCCESS || descriptor == nullptr) {
    if (descriptor != nullptr) {
      LocalFree(descriptor);
    }
    return true; // Unknown ACL: fail closed for explicit custom paths.
  }
  bool writable = false;
  if (dacl != nullptr) {
    const std::array<const wchar_t *, 3> riskySids = {
        L"S-1-1-0",      // Everyone
        L"S-1-5-32-545", // Builtin Users
        L"S-1-5-11",     // Authenticated Users
    };
    constexpr DWORD kWriteMask = FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_EA |
                                 FILE_WRITE_ATTRIBUTES | FILE_DELETE_CHILD | DELETE | WRITE_DAC |
                                 WRITE_OWNER | GENERIC_WRITE | GENERIC_ALL;
    for (DWORD i = 0; i < dacl->AceCount && !writable; ++i) {
      void *rawAce = nullptr;
      if (!GetAce(dacl, i, &rawAce) || rawAce == nullptr) {
        continue;
      }
      const auto *header = static_cast<const ACE_HEADER *>(rawAce);
      if (header->AceType != ACCESS_ALLOWED_ACE_TYPE &&
          header->AceType != ACCESS_ALLOWED_OBJECT_ACE_TYPE) {
        continue;
      }
      const auto *ace = static_cast<const ACCESS_ALLOWED_ACE *>(rawAce);
      if ((ace->Mask & kWriteMask) == 0) {
        continue;
      }
      PSID sid = const_cast<DWORD *>(&ace->SidStart);
      for (const wchar_t *risky : riskySids) {
        PSID riskySid = nullptr;
        if (ConvertStringSidToSidW(risky, &riskySid)) {
          writable = EqualSid(sid, riskySid) != FALSE;
          LocalFree(riskySid);
          if (writable) {
            break;
          }
        }
      }
    }
  }
  LocalFree(descriptor);
  return writable;
}

bool InstallPathWritableByNonAdmin(const std::wstring &canonical) {
  fs::path probe = canonical;
  while (!probe.empty() && !DirectoryExists(probe)) {
    const fs::path parent = probe.parent_path();
    if (parent == probe) {
      break;
    }
    probe = parent;
  }
  return probe.empty() || DirectoryWritableByNonAdmin(probe);
}

bool HasReparseAncestor(const std::wstring &canonical) {
  fs::path current;
  for (const fs::path &part : fs::path(canonical)) {
    current /= part;
    if (DirectoryExists(current) && IsReparsePoint(current)) {
      return true;
    }
  }
  return false;
}

bool ValidateInstallDirectory(const std::wstring &path, bool allowRecordedUnsafe,
                              std::wstring &error) {
  if (path.starts_with(L"\\") || path.starts_with(L"//")) {
    error = L"নেটওয়ার্ক বা device ফোল্ডারে ইনস্টল করা যাবে না।";
    return false;
  }
  const std::wstring canonical = CanonicalPath(path);
  if (canonical.empty() || canonical.size() <= 3 || !fs::path(canonical).is_absolute() ||
      canonical.starts_with(L"\\")) {
    error = L"ইনস্টল ফোল্ডার ঠিক নয়।";
    return false;
  }
  const std::wstring windows = EnvironmentValue(L"SystemRoot");
  const std::wstring programFiles = KnownFolder(FOLDERID_ProgramFiles);
  if ((!windows.empty() && IsPathWithin(canonical, windows)) ||
      EqualInsensitive(canonical, programFiles)) {
    error = L"Windows বা Program Files-এর মূল ফোল্ডারে ইনস্টল করা যাবে না।";
    return false;
  }
  if (HasReparseAncestor(canonical)) {
    error = L"ইনস্টল ফোল্ডারটি নিরাপদ নয় (link/reparse point)।";
    return false;
  }
  if (!allowRecordedUnsafe &&
      (IsUserWritableLocation(canonical) || InstallPathWritableByNonAdmin(canonical))) {
    error = L"ব্যবহারকারীর লেখা যায় এমন ফোল্ডারে ইনস্টল নিরাপদ নয়।";
    return false;
  }
  return true;
}

bool IsRecordedInstallDirectory(const std::wstring &path) {
  const std::wstring recorded = RecordedInstallDirectory();
  return !recorded.empty() && EqualInsensitive(CanonicalPath(path), CanonicalPath(recorded));
}

std::wstring DefaultInstallDirectory() {
  const std::wstring recorded = RecordedInstallDirectory();
  std::wstring error;
  if (!recorded.empty() && ValidateInstallDirectory(recorded, false, error)) {
    return CanonicalPath(recorded);
  }
  return CanonicalPath(KnownFolder(FOLDERID_ProgramFiles) + L"\\Suborno");
}

struct LoadedPayload {
  std::vector<std::uint8_t> file;
  payload::Archive archive;
};

bool LoadOwnPayload(LoadedPayload &loaded, std::wstring &error) {
  if (!ReadFileBytes(OwnExecutablePath(), loaded.file)) {
    error = L"সেটআপ ফাইল পড়া যায়নি।";
    return false;
  }
  std::string payloadError;
  if (!payload::ParseArchive(loaded.file, loaded.archive, payloadError) ||
      !payload::VerifyArchive(loaded.file, loaded.archive, payloadError)) {
    error = L"সেটআপের ভেতরের ফাইল ঠিক নেই: " + Utf8ToWide(payloadError);
    return false;
  }
  if (!EqualInsensitive(Utf8ToWide(loaded.archive.version), kProductVersion)) {
    error = L"সেটআপের সংস্করণ মিলছে না।";
    return false;
  }
  return true;
}

const payload::Entry *FindEntry(const LoadedPayload &loaded, const std::string &path) {
  for (const payload::Entry &entry : loaded.archive.entries) {
    if (entry.path == path) {
      return &entry;
    }
  }
  return nullptr;
}

bool ExtractEntry(const LoadedPayload &loaded, const payload::Entry &entry,
                  const fs::path &destination) {
  std::span<const std::uint8_t> data;
  std::string error;
  return payload::EntryData(loaded.file, loaded.archive, entry, data, error) &&
         WriteFileBytes(destination, data);
}

fs::path DestinationPath(const fs::path &installDir, const std::string &relative) {
  return installDir / fs::path(Utf8ToWide(relative));
}

void ClearStalePendingOperations(const fs::path &installDir, Logger &logger) {
  constexpr wchar_t kSessionManager[] = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager";
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kSessionManager, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY,
                    &key) != ERROR_SUCCESS) {
    return;
  }
  DWORD type = 0;
  DWORD bytes = 0;
  if (RegQueryValueExW(key, L"PendingFileRenameOperations", nullptr, &type, nullptr, &bytes) !=
          ERROR_SUCCESS ||
      type != REG_MULTI_SZ || bytes == 0) {
    RegCloseKey(key);
    return;
  }
  std::vector<wchar_t> buffer((bytes / sizeof(wchar_t)) + 2U, L'\0');
  if (RegQueryValueExW(key, L"PendingFileRenameOperations", nullptr, &type,
                       reinterpret_cast<LPBYTE>(buffer.data()), &bytes) != ERROR_SUCCESS) {
    RegCloseKey(key);
    return;
  }
  std::vector<std::wstring> values;
  for (const wchar_t *cursor = buffer.data(); *cursor != L'\0';
       cursor += std::wcslen(cursor) + 1U) {
    values.emplace_back(cursor);
  }
  std::vector<std::wstring> kept;
  std::size_t removed = 0;
  for (std::size_t i = 0; i < values.size(); i += 2U) {
    std::wstring source = values[i];
    if (source.starts_with(L"\\??\\")) {
      source.erase(0, 4U);
    } else if (source.starts_with(L"\\\\?\\")) {
      source.erase(0, 4U);
    }
    const std::wstring sourceLower = Lower(source);
    const std::wstring fileName = Lower(fs::path(source).filename().wstring());
    const fs::path fontPath = fs::path(KnownFolder(FOLDERID_Fonts)) / L"NotoSansBengali.ttf";
    const bool ours =
        IsPathWithin(source, installDir.wstring()) ||
        IsPathWithin(source, SetupDataDirectory().wstring()) ||
        EqualInsensitive(CanonicalPath(source), CanonicalPath(fontPath.wstring())) ||
        (fileName.starts_with(L"suborno") && fileName.find(L".delete-") != std::wstring::npos) ||
        fileName.starts_with(L"notosansbengali.ttf.delete-");
    if (ours) {
      ++removed;
    } else {
      kept.push_back(values[i]);
      if (i + 1U < values.size()) {
        kept.push_back(values[i + 1U]);
      }
    }
  }
  if (removed > 0) {
    if (kept.empty()) {
      RegDeleteValueW(key, L"PendingFileRenameOperations");
    } else {
      std::vector<wchar_t> output;
      for (const std::wstring &value : kept) {
        output.insert(output.end(), value.begin(), value.end());
        output.push_back(L'\0');
      }
      output.push_back(L'\0');
      RegSetValueExW(key, L"PendingFileRenameOperations", 0, REG_MULTI_SZ,
                     reinterpret_cast<const BYTE *>(output.data()),
                     static_cast<DWORD>(output.size() * sizeof(wchar_t)));
    }
    logger.Log(L"Cleared " + std::to_wstring(removed) +
               L" stale Suborno pending-file operation(s).");
  }
  RegCloseKey(key);
}

bool VerifyTsfRegistration(const fs::path &installDir) {
  std::wstring registered;
  const std::wstring clsidKey =
      std::wstring(kClassesRoot) + L"CLSID\\" + kClsid + L"\\InProcServer32";
  if (!ReadRegistryString(HKEY_LOCAL_MACHINE, clsidKey, L"", registered) ||
      !EqualInsensitive(CanonicalPath(registered),
                        CanonicalPath((installDir / L"SubornoIME.dll").wstring()))) {
    return false;
  }
  const std::wstring profileRoot = std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + kClsid +
                                   L"\\LanguageProfile\\0x00000845\\";
  if (!RegistryKeyExists(HKEY_LOCAL_MACHINE, profileRoot + kProfileGuid)) {
    return false;
  }
  for (int suffix = 502; suffix <= 505; ++suffix) {
    const std::wstring legacy =
        L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E" + std::to_wstring(suffix) + L"}";
    if (RegistryKeyExists(HKEY_LOCAL_MACHINE, profileRoot + legacy)) {
      return false;
    }
  }
  const std::wstring staleRoot = std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + kClsid +
                                 L"\\LanguageProfile\\0x00000409\\";
  for (int suffix = 501; suffix <= 505; ++suffix) {
    const std::wstring stale =
        L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E" + std::to_wstring(suffix) + L"}";
    if (RegistryKeyExists(HKEY_LOCAL_MACHINE, staleRoot + stale)) {
      return false;
    }
  }
  return true;
}

bool TsfRegistrationAbsent() {
  const std::wstring clsidKey = std::wstring(kClassesRoot) + L"CLSID\\" + kClsid;
  if (RegistryKeyExists(HKEY_LOCAL_MACHINE, clsidKey)) {
    return false;
  }
  for (const wchar_t *langid : {L"0x00000845", L"0x00000409"}) {
    const std::wstring root = std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + kClsid +
                              L"\\LanguageProfile\\" + langid + L"\\";
    for (int suffix = 501; suffix <= 505; ++suffix) {
      const std::wstring profile =
          L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E" + std::to_wstring(suffix) + L"}";
      if (RegistryKeyExists(HKEY_LOCAL_MACHINE, root + profile)) {
        return false;
      }
    }
  }
  return true;
}

fs::path Regsvr32Path() {
  return fs::path(KnownFolder(FOLDERID_System)) / L"regsvr32.exe";
}

bool RegisterDll(const fs::path &dll) {
  const ProcessResult result = RunProcess(Regsvr32Path(), L"/s " + QuoteArgument(dll.wstring()));
  return result.started && !result.timedOut && result.exitCode == 0;
}

bool UnregisterDll(const fs::path &dll) {
  const ProcessResult result = RunProcess(Regsvr32Path(), L"/u /s " + QuoteArgument(dll.wstring()));
  return result.started && !result.timedOut && result.exitCode == 0 && TsfRegistrationAbsent();
}

bool CreateShortcut(const fs::path &shortcut, const fs::path &target, const std::wstring &arguments,
                    const fs::path &workingDir) {
  if (!EnsureDirectory(shortcut.parent_path()) || IsReparsePoint(shortcut)) {
    return false;
  }
  const HRESULT comInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  IShellLinkW *link = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void **>(&link));
  if (FAILED(hr) || link == nullptr) {
    if (SUCCEEDED(comInit)) {
      CoUninitialize();
    }
    return false;
  }
  link->SetPath(target.c_str());
  link->SetArguments(arguments.c_str());
  link->SetWorkingDirectory(workingDir.c_str());
  link->SetIconLocation(target.c_str(), 0);
  link->SetDescription(L"সুবর্ণ বাংলা কীবোর্ড");
  IPersistFile *persist = nullptr;
  hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&persist));
  bool ok = false;
  if (SUCCEEDED(hr) && persist != nullptr) {
    ok = SUCCEEDED(persist->Save(shortcut.c_str(), TRUE));
    persist->Release();
  }
  link->Release();
  if (SUCCEEDED(comInit)) {
    CoUninitialize();
  }
  return ok;
}

std::vector<fs::path> StartMenuShortcuts() {
  const fs::path group = fs::path(KnownFolder(FOLDERID_CommonPrograms)) / L"Suborno";
  return {group / L"Suborno IME.lnk", group / L"Suborno Settings.lnk",
          group / L"Suborno On-Screen Keyboard.lnk", group / L"Uninstall Suborno.lnk"};
}

fs::path DesktopShortcut() {
  return fs::path(KnownFolder(FOLDERID_PublicDesktop)) / L"Suborno IME.lnk";
}

bool WriteAssociation(const fs::path &installDir) {
  const std::wstring progIdKey = std::wstring(kClassesRoot) + kProgId;
  const std::wstring exe = (installDir / L"Suborno.exe").wstring();
  bool ok = WriteRegistryString(HKEY_LOCAL_MACHINE, progIdKey, L"", L"Suborno Binary Dictionary");
  ok =
      WriteRegistryString(HKEY_LOCAL_MACHINE, progIdKey + L"\\DefaultIcon", L"", exe + L",0") && ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, progIdKey + L"\\shell\\open\\command", L"",
                           L"\"" + exe + L"\" --verify-dictionary \"%1\"") &&
       ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE,
                           std::wstring(kClassesRoot) + L".sbd\\OpenWithProgids", kProgId, L"") &&
       ok;
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  return ok;
}

bool RemoveAssociation(const fs::path &installDir) {
  const std::wstring progIdKey = std::wstring(kClassesRoot) + kProgId;
  std::wstring command;
  bool ours =
      ReadRegistryString(HKEY_LOCAL_MACHINE, progIdKey + L"\\shell\\open\\command", L"", command) &&
      (Lower(command).find(Lower((installDir / L"Suborno.exe").wstring())) != std::wstring::npos ||
       (Lower(command).find(L"suborno.exe") != std::wstring::npos &&
        Lower(command).find(L"--verify-dictionary") != std::wstring::npos));
  bool ok = true;
  if (ours || !RegistryKeyExists(HKEY_LOCAL_MACHINE, progIdKey)) {
    ok = DeleteRegistryTree(HKEY_LOCAL_MACHINE, progIdKey) && ok;
    ok = DeleteRegistryValue(HKEY_LOCAL_MACHINE,
                             std::wstring(kClassesRoot) + L".sbd\\OpenWithProgids", kProgId) &&
         ok;
  }
  std::wstring machineDefault;
  if (ReadRegistryString(HKEY_LOCAL_MACHINE, std::wstring(kClassesRoot) + L".sbd", L"",
                         machineDefault) &&
      EqualInsensitive(machineDefault, kProgId)) {
    ok = DeleteRegistryValue(HKEY_LOCAL_MACHINE, std::wstring(kClassesRoot) + L".sbd", L"") && ok;
  }
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  return ok;
}

std::wstring InstallDateText() {
  SYSTEMTIME time{};
  GetLocalTime(&time);
  wchar_t buffer[16]{};
  swprintf_s(buffer, L"%04u%02u%02u", time.wYear, time.wMonth, time.wDay);
  return buffer;
}

bool WriteUninstallEntry(const fs::path &installDir, std::uint64_t estimatedKb,
                         bool fontInstalledBySetup) {
  const std::wstring key = UninstallKey(false);
  const std::wstring uninstaller = (installDir / L"SubornoUninstall.exe").wstring();
  bool ok = true;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"DisplayName", L"Suborno") && ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"DisplayVersion", kProductVersion) && ok;
  ok =
      WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"Publisher", L"Suborno IME Contributors") && ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"InstallLocation", installDir.wstring()) && ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"DisplayIcon",
                           (installDir / L"Suborno.exe").wstring() + L",0") &&
       ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"UninstallString",
                           L"\"" + uninstaller + L"\" --uninstall") &&
       ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"QuietUninstallString",
                           L"\"" + uninstaller +
                               L"\" --uninstall --silent --suppress-message-boxes") &&
       ok;
  ok = WriteRegistryString(HKEY_LOCAL_MACHINE, key, L"InstallDate", InstallDateText()) && ok;
  ok = WriteRegistryDword(HKEY_LOCAL_MACHINE, key, L"NoModify", 1) && ok;
  ok = WriteRegistryDword(HKEY_LOCAL_MACHINE, key, L"NoRepair", 1) && ok;
  ok = WriteRegistryDword(HKEY_LOCAL_MACHINE, key, L"EstimatedSize",
                          static_cast<DWORD>(std::min<std::uint64_t>(
                              estimatedKb, std::numeric_limits<DWORD>::max()))) &&
       ok;
  ok = WriteRegistryDword(HKEY_LOCAL_MACHINE, key, L"SubornoFontInstalledBySetup",
                          fontInstalledBySetup ? 1U : 0U) &&
       ok;
  return ok;
}

struct Backup {
  fs::path original;
  fs::path backup;
  bool existed = false;
  std::array<std::uint8_t, 32> sha256{};
  bool hasHash = false;
};

bool RenameAside(const fs::path &original, const std::wstring &tag, std::vector<Backup> &backups) {
  Backup item;
  item.original = original;
  item.existed = FileExists(original);
  if (item.existed) {
    std::vector<std::uint8_t> bytes;
    if (ReadFileBytes(original, bytes)) {
      item.sha256 = payload::Sha256(bytes);
      item.hasHash = true;
    }
  }
  if (!item.existed) {
    backups.push_back(std::move(item));
    return true;
  }
  for (int attempt = 0; attempt < 100; ++attempt) {
    item.backup = original;
    item.backup += L".delete-" + tag + L"-" + std::to_wstring(attempt);
    if (!FileExists(item.backup) &&
        MoveFileExW(original.c_str(), item.backup.c_str(), 0) != FALSE) {
      backups.push_back(std::move(item));
      return true;
    }
  }
  return false;
}

bool RollbackBackups(const std::vector<Backup> &backups, Logger &logger) {
  bool ok = true;
  for (auto iterator = backups.rbegin(); iterator != backups.rend(); ++iterator) {
    std::error_code error;
    fs::remove(iterator->original, error);
    if (!iterator->existed) {
      if (FileExists(iterator->original)) {
        logger.Log(L"Rollback could not remove new file: " + iterator->original.wstring());
        ok = false;
      }
      continue;
    }
    if (!MoveFileExW(iterator->backup.c_str(), iterator->original.c_str(),
                     MOVEFILE_REPLACE_EXISTING)) {
      logger.Log(L"Rollback could not restore: " + iterator->original.wstring());
      ok = false;
      continue;
    }
    if (iterator->hasHash) {
      std::vector<std::uint8_t> restored;
      if (!ReadFileBytes(iterator->original, restored) ||
          payload::Sha256(restored) != iterator->sha256) {
        logger.Log(L"Rollback hash verification failed: " + iterator->original.wstring());
        ok = false;
      }
    }
  }
  return ok;
}

void CommitBackups(const std::vector<Backup> &backups, Logger &logger) {
  for (const Backup &backup : backups) {
    if (!backup.existed) {
      continue;
    }
    bool deleted = false;
    for (int attempt = 0; attempt < 20 && !deleted; ++attempt) {
      deleted =
          DeleteFileW(backup.backup.c_str()) != FALSE || GetLastError() == ERROR_FILE_NOT_FOUND;
      if (!deleted) {
        Sleep(100);
      }
    }
    if (!deleted) {
      if (MoveFileExW(backup.backup.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) != FALSE) {
        logger.Log(L"Renamed old file queued for deletion: " + backup.backup.wstring());
      } else {
        logger.Log(L"Renamed old file remains for later sweep: " + backup.backup.wstring());
      }
    }
  }
}

void SweepRenamedLeftovers(const fs::path &directory, Logger &logger, bool recursive = true) {
  std::error_code error;
  if (!DirectoryExists(directory) || IsReparsePoint(directory)) {
    return;
  }
  const auto sweepItem = [&](const fs::directory_entry &item) {
    std::error_code itemError;
    if (!item.is_regular_file(itemError) || IsReparsePoint(item.path())) {
      return;
    }
    const std::wstring name = Lower(item.path().filename().wstring());
    if (name.starts_with(L"suborno") && name.find(L".delete-") != std::wstring::npos) {
      std::error_code removeError;
      if (fs::remove(item.path(), removeError)) {
        logger.Log(L"Swept renamed leftover: " + item.path().wstring());
      }
    }
  };
  if (recursive) {
    for (const auto &item : fs::recursive_directory_iterator(directory, error)) {
      if (error) {
        break;
      }
      sweepItem(item);
    }
  } else {
    for (const auto &item : fs::directory_iterator(directory, error)) {
      if (error) {
        break;
      }
      sweepItem(item);
    }
  }
}

fs::path SetupDataDirectory() {
  return fs::path(KnownFolder(FOLDERID_ProgramData)) / L"SubornoSetup";
}

bool PrepareSetupDataDirectory(Logger &logger) {
  const fs::path root = SetupDataDirectory();
  if (!EnsureProtectedDirectory(root)) {
    logger.Log(L"Could not create protected setup data directory.");
    return false;
  }
  return true;
}

void SweepOldTransactions(Logger &logger) {
  const fs::path root = SetupDataDirectory();
  std::error_code error;
  if (!DirectoryExists(root) || IsReparsePoint(root)) {
    return;
  }
  for (const auto &item : fs::directory_iterator(root, error)) {
    if (error) {
      break;
    }
    const std::wstring name = item.path().filename().wstring();
    if (item.is_directory(error) && !IsReparsePoint(item.path()) &&
        name.starts_with(L"transaction-")) {
      std::error_code removeError;
      fs::remove_all(item.path(), removeError);
      if (!removeError) {
        logger.Log(L"Swept old setup transaction: " + item.path().wstring());
      }
      continue;
    }
    if (item.is_regular_file(error) && !IsReparsePoint(item.path()) &&
        name.starts_with(L"status-") && name.ends_with(L".log")) {
      std::error_code timeError;
      const auto modified = item.last_write_time(timeError);
      if (!timeError && modified < fs::file_time_type::clock::now() - std::chrono::hours(24)) {
        std::error_code removeError;
        if (fs::remove(item.path(), removeError)) {
          logger.Log(L"Swept old setup status log: " + item.path().wstring());
        }
      }
    }
  }
}

bool InstallFont(const LoadedPayload &loaded, const fs::path &stagedFont, bool previousOwnership,
                 bool &installedBySetup, Logger &logger) {
  const fs::path fontPath = fs::path(KnownFolder(FOLDERID_Fonts)) / L"NotoSansBengali.ttf";
  installedBySetup = previousOwnership;
  const payload::Entry *entry = FindEntry(loaded, "assets/fonts/NotoSansBengali.ttf");
  if (entry == nullptr) {
    return false;
  }
  const auto registerFont = [&]() {
    std::wstring registeredFont;
    if (!ReadRegistryString(HKEY_LOCAL_MACHINE,
                            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
                            L"Noto Sans Bengali (TrueType)", registeredFont) &&
        !WriteRegistryString(HKEY_LOCAL_MACHINE,
                             L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
                             L"Noto Sans Bengali (TrueType)", L"NotoSansBengali.ttf")) {
      return false;
    }
    AddFontResourceExW(fontPath.c_str(), 0, nullptr);
    SendMessageTimeoutW(HWND_BROADCAST, WM_FONTCHANGE, 0, 0, SMTO_ABORTIFHUNG, 2000, nullptr);
    return true;
  };
  if (FileExists(fontPath)) {
    std::vector<std::uint8_t> existing;
    const bool sameFont =
        ReadFileBytes(fontPath, existing) && payload::Sha256(existing) == entry->sha256;
    if (sameFont) {
      logger.Log(L"Noto Sans Bengali font already present; ownership unchanged.");
      return registerFont();
    }
    if (!previousOwnership) {
      logger.Log(L"Existing NotoSansBengali.ttf differs and is not owned by Suborno; "
                 L"leaving it untouched.");
      return true;
    }
    const fs::path renamed = fontPath.wstring() + L".delete-" + NewGuidText();
    if (MoveFileExW(fontPath.c_str(), renamed.c_str(), 0) == FALSE ||
        !CopyFileVerified(stagedFont, fontPath, &entry->sha256)) {
      if (!FileExists(fontPath)) {
        MoveFileExW(renamed.c_str(), fontPath.c_str(), 0);
      }
      return false;
    }
    if (DeleteFileW(renamed.c_str()) == FALSE) {
      MoveFileExW(renamed.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    }
    installedBySetup = true;
    return registerFont();
  }
  if (!CopyFileVerified(stagedFont, fontPath, &entry->sha256)) {
    return false;
  }
  if (!registerFont()) {
    DeleteFileW(fontPath.c_str());
    return false;
  }
  installedBySetup = true;
  return true;
}

void RemoveOwnedFont(bool owned, Logger &logger,
                     const std::array<std::uint8_t, 32> *expectedHash = nullptr) {
  if (!owned) {
    logger.Log(L"Font was not installed by Suborno setup; keeping it.");
    return;
  }
  const fs::path fontPath = fs::path(KnownFolder(FOLDERID_Fonts)) / L"NotoSansBengali.ttf";
  if (expectedHash != nullptr && FileExists(fontPath)) {
    std::vector<std::uint8_t> existing;
    if (!ReadFileBytes(fontPath, existing) || payload::Sha256(existing) != *expectedHash) {
      logger.Log(L"Owned font content changed; keeping font file and registry entry.");
      return;
    }
  }
  RemoveFontResourceExW(fontPath.c_str(), 0, nullptr);
  DeleteRegistryValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
                      L"Noto Sans Bengali (TrueType)");
  if (FileExists(fontPath) && DeleteFileW(fontPath.c_str()) == FALSE) {
    const fs::path renamed = fontPath.wstring() + L".delete-" + NewGuidText();
    if (MoveFileExW(fontPath.c_str(), renamed.c_str(), 0) != FALSE) {
      if (DeleteFileW(renamed.c_str()) == FALSE) {
        MoveFileExW(renamed.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        logger.Log(L"Owned font renamed and queued for deletion.");
      }
    }
  }
  SendMessageTimeoutW(HWND_BROADCAST, WM_FONTCHANGE, 0, 0, SMTO_ABORTIFHUNG, 2000, nullptr);
}

std::vector<RegistrySnapshot> CaptureInstallRegistry() {
  std::vector<RegistrySnapshot> snapshots;
  const std::wstring progIdKey = std::wstring(kClassesRoot) + kProgId;
  snapshots.push_back(CaptureRegistryValue(HKEY_LOCAL_MACHINE, progIdKey, L""));
  snapshots.push_back(CaptureRegistryValue(HKEY_LOCAL_MACHINE, progIdKey + L"\\DefaultIcon", L""));
  snapshots.push_back(
      CaptureRegistryValue(HKEY_LOCAL_MACHINE, progIdKey + L"\\shell\\open\\command", L""));
  snapshots.push_back(CaptureRegistryValue(
      HKEY_LOCAL_MACHINE, std::wstring(kClassesRoot) + L".sbd\\OpenWithProgids", kProgId));
  for (const wchar_t *name :
       {L"DisplayName", L"DisplayVersion", L"Publisher", L"InstallLocation", L"DisplayIcon",
        L"UninstallString", L"QuietUninstallString", L"InstallDate", L"NoModify", L"NoRepair",
        L"EstimatedSize", L"SubornoFontInstalledBySetup"}) {
    snapshots.push_back(CaptureRegistryValue(HKEY_LOCAL_MACHINE, UninstallKey(false), name));
  }
  return snapshots;
}

void RestoreRegistrySnapshots(const std::vector<RegistrySnapshot> &snapshots, Logger &logger) {
  for (auto iterator = snapshots.rbegin(); iterator != snapshots.rend(); ++iterator) {
    if (!RestoreRegistryValue(*iterator)) {
      logger.Log(L"Rollback registry restore failed: " + iterator->subKey + L"\\" +
                 iterator->valueName);
    }
  }
}

int MachineInstall(const Options &options, Logger &logger) {
  LoadedPayload loaded;
  std::wstring error;
  logger.Progress(5, L"সেটআপের ফাইল যাচাই হচ্ছে...");
  if (!IsWindowsSupported() || !LoadOwnPayload(loaded, error)) {
    logger.Log(error.empty() ? L"Windows version is not supported." : error);
    return 1;
  }
  const fs::path installDir =
      CanonicalPath(!options.installDir.empty() ? options.installDir : DefaultInstallDirectory());
  if (!ValidateInstallDirectory(installDir.wstring(), false, error)) {
    logger.Log(error);
    return 1;
  }
  const std::wstring installedVersion = RecordedInstalledVersion();
  if (IsDowngrade(installedVersion) && options.silent) {
    logger.Log(L"Silent downgrade refused.");
    return 1;
  }
  if (!PrepareSetupDataDirectory(logger)) {
    return 1;
  }
  SweepOldTransactions(logger);
  ClearStalePendingOperations(installDir, logger);
  SweepRenamedLeftovers(installDir, logger);

  const std::wstring transactionId = NewGuidText();
  const fs::path transaction = SetupDataDirectory() / (L"transaction-" + transactionId);
  const fs::path staged = transaction / L"new";
  if (!EnsureProtectedDirectory(transaction) || !EnsureDirectory(staged)) {
    logger.Log(L"Could not create protected transaction directory.");
    return 1;
  }
  logger.Progress(15, L"প্রোগ্রাম ফাইল প্রস্তুত হচ্ছে...");
  for (const payload::Entry &entry : loaded.archive.entries) {
    if (!ExtractEntry(loaded, entry, DestinationPath(staged, entry.path))) {
      logger.Log(L"Payload extraction failed: " + Utf8ToWide(entry.path));
      std::error_code removeError;
      fs::remove_all(transaction, removeError);
      return 1;
    }
  }
  const fs::path stagedUninstaller = transaction / L"SubornoUninstall.exe";
  std::vector<std::uint8_t> ownBytes;
  if (!ReadFileBytes(OwnExecutablePath(), ownBytes) ||
      !WriteFileBytes(stagedUninstaller, ownBytes)) {
    logger.Log(L"Could not stage the native uninstaller.");
    std::error_code removeError;
    fs::remove_all(transaction, removeError);
    return 1;
  }

  const bool hadInstall = FileExists(installDir / L"SubornoIME.dll") ||
                          RegistryKeyExists(HKEY_LOCAL_MACHINE, UninstallKey(false)) ||
                          RegistryKeyExists(HKEY_LOCAL_MACHINE, UninstallKey(true));
  DWORD previousFontOwnership = 0;
  ReadRegistryDword(HKEY_LOCAL_MACHINE, UninstallKey(false), L"SubornoFontInstalledBySetup",
                    previousFontOwnership);
  const std::vector<RegistrySnapshot> registrySnapshots = CaptureInstallRegistry();

  std::wstring previousRegisteredDll;
  ReadRegistryString(HKEY_LOCAL_MACHINE,
                     std::wstring(kClassesRoot) + L"CLSID\\" + kClsid + L"\\InProcServer32", L"",
                     previousRegisteredDll);
  logger.Progress(28, L"আগের কীবোর্ড নিরাপদে বন্ধ হচ্ছে...");
  bool unregisteredOld = false;
  if (hadInstall && !TsfRegistrationAbsent()) {
    const fs::path bootstrapDll = staged / L"SubornoIME.dll";
    if (!UnregisterDll(bootstrapDll)) {
      logger.Log(L"Could not unregister the previous TSF profile.");
      std::error_code removeError;
      fs::remove_all(transaction, removeError);
      return kExitRegistrationOrProvisioningFailed;
    }
    unregisteredOld = true;
  }

  if (!EnsureDirectory(installDir)) {
    logger.Log(L"Could not create the install directory.");
    if (unregisteredOld && !previousRegisteredDll.empty() &&
        FileExists(fs::path(previousRegisteredDll))) {
      RegisterDll(fs::path(previousRegisteredDll));
    }
    std::error_code removeError;
    fs::remove_all(transaction, removeError);
    return 1;
  }

  std::vector<Backup> backups;
  std::set<std::wstring> backupPaths;
  const auto addBackup = [&](const fs::path &path) {
    const std::wstring key = Lower(path.wstring());
    if (backupPaths.insert(key).second) {
      return RenameAside(path, transactionId, backups);
    }
    return true;
  };
  bool prepared = true;
  for (const payload::Entry &entry : loaded.archive.entries) {
    prepared = addBackup(DestinationPath(installDir, entry.path)) && prepared;
  }
  prepared = addBackup(installDir / L"SubornoUninstall.exe") && prepared;
  prepared = addBackup(installDir / L"unins000.exe") && prepared;
  prepared = addBackup(installDir / L"unins000.dat") && prepared;
  std::error_code iterateError;
  if (DirectoryExists(installDir)) {
    for (const auto &item : fs::directory_iterator(installDir, iterateError)) {
      if (iterateError) {
        break;
      }
      const std::wstring name = Lower(item.path().filename().wstring());
      if (item.is_regular_file(iterateError) &&
          ((name.starts_with(L"subornoime") || name.starts_with(L"subornotsf")) &&
           name.ends_with(L".dll"))) {
        prepared = addBackup(item.path()) && prepared;
      }
    }
  }
  const std::vector<fs::path> shortcuts = StartMenuShortcuts();
  for (const fs::path &shortcut : shortcuts) {
    prepared = addBackup(shortcut) && prepared;
  }
  prepared = addBackup(DesktopShortcut()) && prepared;

  bool fontInstalledBySetup = false;
  const auto rollback = [&](const std::wstring &message) -> bool {
    logger.Log(message);
    if (!TsfRegistrationAbsent()) {
      UnregisterDll(staged / L"SubornoIME.dll");
    }
    if (fontInstalledBySetup && previousFontOwnership == 0) {
      RemoveOwnedFont(true, logger);
    }
    RestoreRegistrySnapshots(registrySnapshots, logger);
    bool ok = RollbackBackups(backups, logger);
    const fs::path restoreDll =
        !previousRegisteredDll.empty() && FileExists(fs::path(previousRegisteredDll))
            ? fs::path(previousRegisteredDll)
            : installDir / L"SubornoIME.dll";
    if (hadInstall && FileExists(restoreDll)) {
      if (RegisterDll(restoreDll) && VerifyTsfRegistration(restoreDll.parent_path())) {
        logger.Log(L"Previous Suborno registration restored.");
      } else {
        logger.Log(L"Previous registration restore needs repair reinstall.");
        ok = false;
      }
    } else if (hadInstall && unregisteredOld) {
      logger.Log(L"Previous DLL missing; registration restore needs repair reinstall.");
      ok = false;
    }
    std::error_code removeError;
    fs::remove_all(transaction, removeError);
    if (!ok) {
      logger.Log(L"Rollback incomplete; repair reinstall is required.");
    }
    return ok;
  };

  if (!prepared) {
    return rollback(L"Could not rename old files aside; installation rolled back.")
               ? 1
               : kExitRollbackIncomplete;
  }

  logger.Progress(45, L"প্রোগ্রাম ফাইল কপি হচ্ছে...");
  std::uint64_t estimatedBytes = ownBytes.size();
  for (const payload::Entry &entry : loaded.archive.entries) {
    estimatedBytes += entry.size;
    const fs::path source = DestinationPath(staged, entry.path);
    const fs::path destination = DestinationPath(installDir, entry.path);
    if (!CopyFileVerified(source, destination, &entry.sha256)) {
      return rollback(L"File copy failed: " + Utf8ToWide(entry.path)) ? 1 : kExitRollbackIncomplete;
    }
  }
  if (!CopyFileVerified(stagedUninstaller, installDir / L"SubornoUninstall.exe", nullptr)) {
    return rollback(L"Native uninstaller copy failed.") ? 1 : kExitRollbackIncomplete;
  }

  logger.Progress(62, L"বাংলা অভিধান ও ফন্ট যোগ হচ্ছে...");
  if (!InstallFont(loaded, staged / L"assets" / L"fonts" / L"NotoSansBengali.ttf",
                   previousFontOwnership != 0, fontInstalledBySetup, logger)) {
    return rollback(L"Font installation failed.") ? 1 : kExitRollbackIncomplete;
  }

  logger.Progress(72, L"শর্টকাট তৈরি হচ্ছে...");
  const fs::path host = installDir / L"Suborno.exe";
  bool shortcutsOk = true;
  shortcutsOk = CreateShortcut(shortcuts[0], host, L"", installDir) && shortcutsOk;
  shortcutsOk = CreateShortcut(shortcuts[1], host, L"--settings", installDir) && shortcutsOk;
  shortcutsOk = CreateShortcut(shortcuts[2], host, L"--osk", installDir) && shortcutsOk;
  shortcutsOk = CreateShortcut(shortcuts[3], installDir / L"SubornoUninstall.exe", L"--uninstall",
                               installDir) &&
                shortcutsOk;
  const bool wantDesktop =
      options.desktopIconSpecified
          ? options.desktopIcon
          : std::any_of(backups.begin(), backups.end(), [](const Backup &backup) {
              return backup.existed &&
                     EqualInsensitive(backup.original.filename().wstring(), L"Suborno IME.lnk") &&
                     Lower(backup.original.parent_path().wstring()).find(L"desktop") !=
                         std::wstring::npos;
            });
  if (wantDesktop) {
    shortcutsOk = CreateShortcut(DesktopShortcut(), host, L"", installDir) && shortcutsOk;
  }
  if (!shortcutsOk) {
    return rollback(L"Shortcut creation failed.") ? 1 : kExitRollbackIncomplete;
  }

  logger.Progress(80, L"ফাইল সম্পর্ক ও আনইনস্টল তথ্য লেখা হচ্ছে...");
  if (!WriteAssociation(installDir) ||
      !WriteUninstallEntry(installDir, estimatedBytes / 1024U, fontInstalledBySetup)) {
    return rollback(L"Registry installation failed.") ? 1 : kExitRollbackIncomplete;
  }

  logger.Progress(88, L"বাংলা কীবোর্ড নিবন্ধন হচ্ছে...");
  if (!RegisterDll(installDir / L"SubornoIME.dll") || !VerifyTsfRegistration(installDir)) {
    return rollback(L"TSF registration or readback verification failed.")
               ? kExitRegistrationOrProvisioningFailed
               : kExitRollbackIncomplete;
  }

  DeleteRegistryTree(HKEY_LOCAL_MACHINE, UninstallKey(true));
  CommitBackups(backups, logger);
  std::error_code removeError;
  fs::remove_all(transaction, removeError);
  logger.Progress(94, L"মেশিন ইনস্টল শেষ; ব্যবহারকারীর সেটআপ বাকি...");
  logger.Log(L"Machine install committed to " + installDir.wstring());
  return 0;
}

int MachineUninstall(const Options &options, Logger &logger) {
  LoadedPayload loaded;
  std::wstring error;
  logger.Progress(5, L"আনইনস্টলের ফাইল যাচাই হচ্ছে...");
  if (!LoadOwnPayload(loaded, error)) {
    logger.Log(error);
    return 1;
  }
  std::wstring recorded = RecordedInstallDirectory();
  const fs::path installDir =
      CanonicalPath(!options.installDir.empty() ? options.installDir
                    : !recorded.empty() ? recorded
                                        : fs::path(OwnExecutablePath()).parent_path().wstring());
  if (!ValidateInstallDirectory(installDir.wstring(),
                                IsRecordedInstallDirectory(installDir.wstring()), error)) {
    logger.Log(error);
    return 1;
  }
  const bool recordedHere = EqualInsensitive(CanonicalPath(recorded), installDir.wstring());
  const bool knownInstall =
      recordedHere &&
      (FileExists(installDir / L"Suborno.exe") || FileExists(installDir / L"SubornoIME.dll") ||
       FileExists(installDir / L"SubornoUninstall.exe") ||
       RegistryKeyExists(HKEY_LOCAL_MACHINE, UninstallKey(false)) ||
       RegistryKeyExists(HKEY_LOCAL_MACHINE, UninstallKey(true)));
  if (!knownInstall) {
    logger.Log(L"Refusing to uninstall an unknown directory: " + installDir.wstring());
    return 1;
  }
  if (!PrepareSetupDataDirectory(logger)) {
    return 1;
  }
  SweepOldTransactions(logger);
  ClearStalePendingOperations(installDir, logger);

  const std::wstring transactionId = NewGuidText();
  const fs::path transaction = SetupDataDirectory() / (L"transaction-" + transactionId);
  if (!EnsureProtectedDirectory(transaction)) {
    return 1;
  }
  const payload::Entry *dllEntry = FindEntry(loaded, "SubornoIME.dll");
  const payload::Entry *helperEntry = FindEntry(loaded, "SubornoTsfCleanup.exe");
  if (dllEntry == nullptr || helperEntry == nullptr ||
      !ExtractEntry(loaded, *dllEntry, transaction / L"SubornoIME.dll") ||
      !ExtractEntry(loaded, *helperEntry, transaction / L"SubornoTsfCleanup.exe")) {
    logger.Log(L"Could not extract verified uninstall bootstrap files.");
    std::error_code removeError;
    fs::remove_all(transaction, removeError);
    return 1;
  }

  logger.Progress(25, L"বাংলা কীবোর্ড নিবন্ধন সরানো হচ্ছে...");
  if (!TsfRegistrationAbsent()) {
    std::wstring registered;
    const std::wstring clsidKey =
        std::wstring(kClassesRoot) + L"CLSID\\" + kClsid + L"\\InProcServer32";
    if (!ReadRegistryString(HKEY_LOCAL_MACHINE, clsidKey, L"", registered) ||
        !EqualInsensitive(CanonicalPath(registered),
                          CanonicalPath((installDir / L"SubornoIME.dll").wstring()))) {
      logger.Log(L"TSF registry points to an unexpected DLL; uninstall stopped.");
      std::error_code removeError;
      fs::remove_all(transaction, removeError);
      return kExitRegistrationOrProvisioningFailed;
    }
    if (!UnregisterDll(transaction / L"SubornoIME.dll")) {
      logger.Log(L"TSF unregister failed; no files were removed.");
      std::error_code removeError;
      fs::remove_all(transaction, removeError);
      return kExitRegistrationOrProvisioningFailed;
    }
  }

  logger.Progress(40, L"ব্যবহৃত DLL নিরাপদে সরানো হচ্ছে...");
  const ProcessResult renameResult =
      RunProcess(transaction / L"SubornoTsfCleanup.exe",
                 QuoteArgument(installDir.wstring()) + L" --rename-dlls-for-uninstall");
  if (!renameResult.started || renameResult.timedOut || renameResult.exitCode != 0) {
    logger.Log(L"Locked DLL rename failed; attempting registration restore.");
    if (FileExists(installDir / L"SubornoIME.dll")) {
      RegisterDll(installDir / L"SubornoIME.dll");
    }
    std::error_code removeError;
    fs::remove_all(transaction, removeError);
    return 1;
  }

  DWORD fontOwnership = 0;
  ReadRegistryDword(HKEY_LOCAL_MACHINE, UninstallKey(false), L"SubornoFontInstalledBySetup",
                    fontOwnership);

  logger.Progress(58, L"শর্টকাট ও ফাইল সম্পর্ক সরানো হচ্ছে...");
  for (const fs::path &shortcut : StartMenuShortcuts()) {
    DeleteFileW(shortcut.c_str());
  }
  DeleteFileW(DesktopShortcut().c_str());
  std::error_code removeError;
  fs::remove(StartMenuShortcuts().front().parent_path(), removeError);
  RemoveAssociation(installDir);
  const payload::Entry *fontEntry = FindEntry(loaded, "assets/fonts/NotoSansBengali.ttf");
  RemoveOwnedFont(fontOwnership != 0, logger, fontEntry == nullptr ? nullptr : &fontEntry->sha256);

  logger.Progress(72, L"প্রোগ্রাম ফাইল সরানো হচ্ছে...");
  std::vector<Backup> removals;
  bool removalsOk = true;
  for (const payload::Entry &entry : loaded.archive.entries) {
    removalsOk =
        RenameAside(DestinationPath(installDir, entry.path), transactionId, removals) && removalsOk;
  }
  removalsOk = RenameAside(installDir / L"unins000.exe", transactionId, removals) && removalsOk;
  removalsOk = RenameAside(installDir / L"unins000.dat", transactionId, removals) && removalsOk;
  CommitBackups(removals, logger);
  for (const payload::Entry &entry : loaded.archive.entries) {
    if (FileExists(DestinationPath(installDir, entry.path))) {
      logger.Log(L"Program file remains after uninstall rename: " + Utf8ToWide(entry.path));
      removalsOk = false;
    }
  }
  if (!removalsOk) {
    logger.Log(L"Uninstall incomplete; uninstall entry kept for retry.");
    std::error_code removeError;
    fs::remove_all(transaction, removeError);
    return 1;
  }

  const fs::path runningUninstaller = installDir / L"SubornoUninstall.exe";
  if (FileExists(runningUninstaller)) {
    const fs::path renamed = transaction / (L"SubornoUninstall.exe.delete-" + transactionId);
    if (MoveFileExW(runningUninstaller.c_str(), renamed.c_str(), 0) != FALSE) {
      if (DeleteFileW(renamed.c_str()) == FALSE) {
        MoveFileExW(renamed.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        logger.Log(L"Running uninstaller renamed and queued for deletion.");
      }
    } else {
      std::vector<Backup> uninstallerRemoval;
      RenameAside(runningUninstaller, transactionId, uninstallerRemoval);
      CommitBackups(uninstallerRemoval, logger);
    }
  }

  DeleteRegistryTree(HKEY_LOCAL_MACHINE, UninstallKey(false));
  DeleteRegistryTree(HKEY_LOCAL_MACHINE, UninstallKey(true));

  const std::array<fs::path, 8> directories = {installDir / L"assets" / L"icons",
                                               installDir / L"assets" / L"fonts",
                                               installDir / L"assets" / L"dictionaries",
                                               installDir / L"assets" / L"suggestion",
                                               installDir / L"assets" / L"layouts",
                                               installDir / L"assets",
                                               installDir / L"docs",
                                               installDir / L"licenses"};
  for (const fs::path &directory : directories) {
    std::error_code directoryError;
    fs::remove(directory, directoryError);
  }
  SweepRenamedLeftovers(installDir, logger);
  std::error_code installRemoveError;
  if (!fs::remove(installDir, installRemoveError)) {
    logger.Log(L"Install directory remains because unknown or locked files exist: " +
               installDir.wstring());
    if (DirectoryExists(installDir)) {
      for (const auto &item : fs::directory_iterator(installDir, installRemoveError)) {
        logger.Log(L"Remaining install entry: " + item.path().wstring());
      }
    }
  }
  fs::remove_all(transaction, removeError);
  logger.Progress(90, L"মেশিন আনইনস্টল শেষ; ব্যবহারকারীর সেটিংস যাচাই বাকি...");
  return 0;
}

fs::path StatusPath(const std::wstring &statusId) {
  return SetupDataDirectory() / (L"status-" + statusId + L".log");
}

void AppendFileToLog(const fs::path &source, Logger &logger) {
  std::ifstream input(source, std::ios::binary);
  if (!input) {
    return;
  }
  std::string line;
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    logger.Log(Utf8ToWide(line));
  }
}

int RunWorkerDirect(const Options &options, Logger &logger) {
  return options.uninstall ? MachineUninstall(options, logger) : MachineInstall(options, logger);
}

int RunElevatedMachinePhase(const Options &options, Logger &logger,
                            const ProgressCallback &progress) {
  if (IsCurrentProcessElevated()) {
    logger.Log(L"Setup is already elevated; machine phase runs in-process. "
               L"Per-user provisioning still runs in this account context.");
    return RunWorkerDirect(options, logger);
  }
  const std::wstring statusId = NewGuidText();
  std::wstring arguments = L"--elevated-worker";
  arguments += options.uninstall ? L" --operation=uninstall" : L" --operation=install";
  arguments += L" --status-id=" + statusId;
  arguments += L" --install-dir=" + QuoteArgument(options.installDir);
  if (options.silent) {
    arguments += L" --silent";
  }
  if (options.desktopIconSpecified) {
    arguments += options.desktopIcon ? L" --desktop-icon=1" : L" --desktop-icon=0";
  }
  SHELLEXECUTEINFOW execute{};
  execute.cbSize = sizeof(execute);
  execute.fMask = SEE_MASK_NOCLOSEPROCESS;
  execute.lpVerb = L"runas";
  const std::wstring own = OwnExecutablePath();
  execute.lpFile = own.c_str();
  execute.lpParameters = arguments.c_str();
  std::vector<wchar_t> systemDirectory(32768);
  const UINT systemLength =
      GetSystemDirectoryW(systemDirectory.data(), static_cast<UINT>(systemDirectory.size()));
  if (systemLength > 0 && systemLength < systemDirectory.size()) {
    execute.lpDirectory = systemDirectory.data();
  }
  execute.nShow = SW_HIDE;
  if (!ShellExecuteExW(&execute) || execute.hProcess == nullptr) {
    const DWORD error = GetLastError();
    logger.Log(L"Administrator permission was not granted. Error " + std::to_wstring(error));
    return error == ERROR_CANCELLED ? ERROR_CANCELLED : 1;
  }
  std::size_t consumedLines = 0;
  while (WaitForSingleObject(execute.hProcess, 150) == WAIT_TIMEOUT) {
    std::ifstream input(StatusPath(statusId), std::ios::binary);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
      lines.push_back(line);
    }
    for (; consumedLines < lines.size(); ++consumedLines) {
      const std::wstring wide = Utf8ToWide(lines[consumedLines]);
      if (wide.starts_with(L"PROGRESS ") && progress) {
        const std::size_t secondSpace = wide.find(L' ', 9);
        if (secondSpace != std::wstring::npos) {
          try {
            progress(std::stoi(wide.substr(9, secondSpace - 9)), wide.substr(secondSpace + 1U));
          } catch (...) {
          }
        }
      }
    }
  }
  DWORD exitCode = 1;
  GetExitCodeProcess(execute.hProcess, &exitCode);
  CloseHandle(execute.hProcess);
  AppendFileToLog(StatusPath(statusId), logger);
  DeleteFileW(StatusPath(statusId).c_str());
  return static_cast<int>(exitCode);
}

struct ExtractedHelper {
  fs::path directory;
  fs::path executable;
  ~ExtractedHelper() {
    if (!directory.empty()) {
      std::error_code error;
      fs::remove_all(directory, error);
    }
  }
};

bool ExtractCleanupHelper(ExtractedHelper &helper, Logger &logger) {
  LoadedPayload loaded;
  std::wstring error;
  if (!LoadOwnPayload(loaded, error)) {
    logger.Log(error);
    return false;
  }
  const payload::Entry *entry = FindEntry(loaded, "SubornoTsfCleanup.exe");
  if (entry == nullptr) {
    logger.Log(L"Cleanup helper missing from payload.");
    return false;
  }
  const fs::path temp = fs::temp_directory_path() / (L"SubornoSetup-" + NewGuidText());
  if (!EnsureDirectory(temp)) {
    return false;
  }
  helper.directory = temp;
  helper.executable = temp / L"SubornoTsfCleanup.exe";
  return ExtractEntry(loaded, *entry, helper.executable);
}

bool RunHelperMode(const ExtractedHelper &helper, const fs::path &installDir, const wchar_t *mode,
                   Logger &logger, bool warningOnly) {
  const ProcessResult result =
      RunProcess(helper.executable, QuoteArgument(installDir.wstring()) + L" " + mode);
  const bool ok = result.started && !result.timedOut && result.exitCode == 0;
  logger.Log(std::wstring(mode) + (ok ? L" PASS" : L" FAIL exit=") +
             (ok ? L"" : std::to_wstring(result.exitCode)));
  return ok || warningOnly;
}

bool QuitHost(const fs::path &installDir, Logger &logger, bool failClosed) {
  const fs::path host = installDir / L"Suborno.exe";
  if (!FileExists(host)) {
    logger.Log(L"Host executable absent; quit step skipped.");
    return true;
  }
  const ProcessResult result = RunProcess(host, L"--quit", 15000);
  const bool ok = result.started && !result.timedOut && result.exitCode == 0;
  logger.Log(std::wstring(L"Host --quit ") + (ok ? L"PASS" : L"FAIL"));
  return ok || !failClosed;
}

fs::path ResolveInstallDir(const Options &options) {
  if (!options.installDir.empty()) {
    return CanonicalPath(options.installDir);
  }
  const std::wstring recorded = RecordedInstallDirectory();
  if (!recorded.empty()) {
    if (options.uninstall) {
      return CanonicalPath(recorded);
    }
    std::wstring error;
    if (ValidateInstallDirectory(recorded, false, error)) {
      return CanonicalPath(recorded);
    }
    return CanonicalPath(KnownFolder(FOLDERID_ProgramFiles) + L"\\Suborno");
  }
  if (options.uninstall && EqualInsensitive(fs::path(OwnExecutablePath()).filename().wstring(),
                                            L"SubornoUninstall.exe")) {
    return CanonicalPath(fs::path(OwnExecutablePath()).parent_path().wstring());
  }
  return CanonicalPath(KnownFolder(FOLDERID_ProgramFiles) + L"\\Suborno");
}

struct SetupMutex {
  HANDLE handle = nullptr;
  bool acquired = false;
  explicit SetupMutex(const wchar_t *name) {
    handle = CreateMutexW(nullptr, FALSE, name);
    if (handle != nullptr) {
      const DWORD wait = WaitForSingleObject(handle, 0);
      acquired = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
    }
  }
  ~SetupMutex() {
    if (acquired) {
      ReleaseMutex(handle);
    }
    if (handle != nullptr) {
      CloseHandle(handle);
    }
  }
  SetupMutex(const SetupMutex &) = delete;
  SetupMutex &operator=(const SetupMutex &) = delete;
};

Logger MakeParentLogger(const Options &options, const ProgressCallback &progress) {
  fs::path logPath = options.logPath;
  if (logPath.empty()) {
    logPath = fs::temp_directory_path() / (L"Suborno Setup " + NewGuidText() + L".log");
  }
  return Logger(logPath, progress);
}

} // namespace

std::wstring OwnExecutablePath() {
  std::vector<wchar_t> buffer(32768);
  const DWORD length =
      GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
  return length == 0 ? std::wstring{} : std::wstring(buffer.data(), length);
}

std::wstring RecordedInstallDirectory() {
  std::wstring value;
  if (ReadRegistryString(HKEY_LOCAL_MACHINE, UninstallKey(false), L"InstallLocation", value) &&
      !value.empty()) {
    return value;
  }
  if (ReadRegistryString(HKEY_LOCAL_MACHINE, UninstallKey(true), L"InstallLocation", value)) {
    return value;
  }
  return {};
}

std::wstring RecordedInstalledVersion() {
  std::wstring value;
  if (ReadRegistryString(HKEY_LOCAL_MACHINE, UninstallKey(false), L"DisplayVersion", value) &&
      !value.empty()) {
    return value;
  }
  if (ReadRegistryString(HKEY_LOCAL_MACHINE, UninstallKey(true), L"DisplayVersion", value)) {
    return value;
  }
  return {};
}

bool IsDowngrade(const std::wstring &installedVersion) {
  if (installedVersion.empty()) {
    return false;
  }
  const ParsedVersion installed = ParseVersion(installedVersion);
  const ParsedVersion current = ParseVersion(kProductVersion);
  if (!installed.valid || !current.valid) {
    return true;
  }
  return installed.parts > current.parts;
}

bool VerifyOwnPayload(std::wstring &version, std::wstring &error) {
  LoadedPayload loaded;
  if (!LoadOwnPayload(loaded, error)) {
    return false;
  }
  version = Utf8ToWide(loaded.archive.version);
  error.clear();
  return true;
}

bool IsCurrentProcessElevated() {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
    return false;
  }
  TOKEN_ELEVATION elevation{};
  DWORD bytes = sizeof(elevation);
  const bool ok =
      GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &bytes) != FALSE &&
      elevation.TokenIsElevated != 0;
  CloseHandle(token);
  return ok;
}

int RunElevatedWorker(const Options &options, const std::wstring &statusId) {
  if (!IsGuidText(statusId) || !IsCurrentProcessElevated()) {
    return ERROR_ACCESS_DENIED;
  }
  Logger bootstrapLogger(fs::path{}, nullptr);
  if (!PrepareSetupDataDirectory(bootstrapLogger)) {
    return 1;
  }
  SetupMutex mutex(L"Global\\SubornoSetupWorker");
  Logger logger(StatusPath(statusId), nullptr);
  if (!mutex.acquired) {
    logger.Log(L"Another Suborno setup worker is already running.");
    return ERROR_BUSY;
  }
  logger.Log(options.uninstall ? L"Elevated uninstall worker started."
                               : L"Elevated install worker started.");
  const int result = RunWorkerDirect(options, logger);
  logger.Log(L"Elevated worker exit=" + std::to_wstring(result));
  return result;
}

int RunInstall(const Options &options, const ProgressCallback &progress, std::wstring &error) {
  error.clear();
  SetupMutex mutex(L"Local\\SubornoSetup");
  Logger logger = MakeParentLogger(options, progress);
  if (!mutex.acquired) {
    error = L"সুবর্ণ সেটআপ ইতিমধ্যে চলছে।";
    logger.Log(error);
    return ERROR_BUSY;
  }
  logger.Log(
      L"No Windows language prerequisite is required. Suborno custom native setup started. Log: " +
      logger.path().wstring());
  std::wstring version;
  logger.Progress(2, L"সেটআপের ফাইল যাচাই হচ্ছে...");
  if (!VerifyOwnPayload(version, error)) {
    logger.Log(error);
    return 1;
  }
  const fs::path installDir = ResolveInstallDir(options);
  if (!ValidateInstallDirectory(installDir.wstring(), false, error)) {
    logger.Log(error);
    return 1;
  }
  Options machineOptions = options;
  machineOptions.installDir = installDir.wstring();
  QuitHost(installDir, logger, false);

  const int machineResult = RunElevatedMachinePhase(machineOptions, logger, progress);
  if (machineResult != 0) {
    error = machineResult == ERROR_CANCELLED
                ? L"প্রশাসকের অনুমতি দেওয়া হয়নি। আগের সংস্করণ ঠিক আছে।"
                : L"ইনস্টল শেষ হয়নি। আগের সেটিংস ও শেখা শব্দ নিরাপদ আছে।";
    logger.Log(error);
    return machineResult;
  }

  logger.Progress(95, L"আপনার জন্য বাংলা কীবোর্ড চালু হচ্ছে...");
  const ProcessResult provision =
      RunProcess(installDir / L"Suborno.exe", L"--provision-input", 60000);
  if (!provision.started || provision.timedOut || provision.exitCode != 0) {
    error = L"কীবোর্ড চালু করার ধাপ শেষ হয়নি। আবার সেটআপ চালান।";
    logger.Log(error + L" exit=" + std::to_wstring(provision.exitCode));
    return kExitRegistrationOrProvisioningFailed;
  }
  WriteRegistryDword(HKEY_CURRENT_USER, L"Software\\Suborno", L"InstallSessionActivationPending", 1,
                     0);
  ExtractedHelper helper;
  if (ExtractCleanupHelper(helper, logger)) {
    RunHelperMode(helper, installDir, L"--claim-sbd-association-if-unclaimed", logger, true);
  }
  logger.Progress(100, L"ইনস্টল সম্পন্ন হয়েছে।");
  logger.Log(L"Install PASS. Log: " + logger.path().wstring());
  return 0;
}

int RunUninstall(const Options &options, const ProgressCallback &progress, std::wstring &error) {
  error.clear();
  SetupMutex mutex(L"Local\\SubornoSetup");
  Logger logger = MakeParentLogger(options, progress);
  if (!mutex.acquired) {
    error = L"সুবর্ণ সেটআপ ইতিমধ্যে চলছে।";
    logger.Log(error);
    return ERROR_BUSY;
  }
  logger.Log(L"Suborno custom native uninstall started. Log: " + logger.path().wstring());
  std::wstring version;
  if (!VerifyOwnPayload(version, error)) {
    logger.Log(error);
    return 1;
  }
  const fs::path installDir = ResolveInstallDir(options);
  if (!ValidateInstallDirectory(installDir.wstring(),
                                IsRecordedInstallDirectory(installDir.wstring()), error)) {
    logger.Log(error);
    return 1;
  }
  ExtractedHelper helper;
  if (!ExtractCleanupHelper(helper, logger)) {
    error = L"আনইনস্টলের সহায়ক ফাইল প্রস্তুত হয়নি।";
    return 1;
  }
  logger.Progress(10, L"সুবর্ণ বন্ধ হচ্ছে...");
  if (!QuitHost(installDir, logger, true)) {
    error = L"সুবর্ণ বন্ধ করা যায়নি; কিছুই মুছে ফেলা হয়নি।";
    logger.Log(error);
    return 1;
  }
  Options machineOptions = options;
  machineOptions.installDir = installDir.wstring();
  const int machineResult = RunElevatedMachinePhase(machineOptions, logger, progress);
  if (machineResult != 0) {
    error = machineResult == ERROR_CANCELLED ? L"প্রশাসকের অনুমতি দেওয়া হয়নি। সুবর্ণ এখনো আছে।"
                                             : L"আনইনস্টল শেষ হয়নি। সেটিংস ও শেখা শব্দ নিরাপদ আছে।";
    logger.Log(error);
    return machineResult;
  }

  logger.Progress(92, L"আপনার সেটিংস যাচাই হচ্ছে...");
  RunHelperMode(helper, installDir, L"--restore-default-input", logger, true);
  DeleteRegistryValue(HKEY_CURRENT_USER, L"Software\\Suborno", L"DefaultTipConfigured", 0);
  RunHelperMode(helper, installDir, L"--remove-autostart", logger, true);
  RunHelperMode(helper, installDir, L"--restore-indicator", logger, true);
  RunHelperMode(helper, installDir, L"--remove-sbd-association-if-ours", logger, true);
  if (options.deleteAllData &&
      !RunHelperMode(helper, installDir, L"--delete-user-data", logger, false)) {
    error = L"প্রোগ্রাম মুছে গেছে, কিন্তু সেটিংস ও শেখা শব্দ মুছতে পারিনি। আবার চেষ্টা করুন।";
    logger.Log(error);
    return 1;
  }
  if (!options.deleteAllData) {
    logger.Log(L"Settings and learned words kept by default.");
  }
  SweepRenamedLeftovers(installDir, logger);
  SweepRenamedLeftovers(fs::temp_directory_path(), logger, false);
  SweepRenamedLeftovers(installDir.parent_path(), logger, false);
  logger.Progress(100, L"আনইনস্টল সম্পন্ন হয়েছে।");
  logger.Log(L"Uninstall PASS. Log: " + logger.path().wstring());
  return 0;
}

} // namespace suborno::installer
