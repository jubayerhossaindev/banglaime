// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// Native Restart Manager helper used for in-place Suborno upgrades/replacements.
// An upgrade (--rename-for-upgrade) never closes user applications: the old
// TSF DLL/host/cleanup binaries are renamed aside to unique names (a mapped
// image can be renamed on the same volume), new files take the original
// names, and only the unique names may be queued for restart deletion.
// During
// explicit uninstall (--rename-dlls-for-uninstall) it moves each already
// unregistered TSF DLL out of the install directory to a unique
// *.dll.delete-<random> name (in %TEMP% when on the same volume, otherwise
// beside the install directory, otherwise renamed in place), deletes it
// immediately when possible, and otherwise queues only that unique name for
// deletion at the next restart, so the original DLL name is free at once and
// reinstalling before a restart can never lose the new DLL to a stale
// pending-delete entry (BUG-020/028).

// The Restart Manager SDK header depends on declarations from windows.h.
// Keep this Windows SDK include order stable across clang-format runs.
// clang-format off
#include <windows.h>
#include <restartmanager.h>
#include <initguid.h>
#include <msctf.h>
#include <knownfolders.h>
#include <shlobj.h>
// clang-format on

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <iostream>
#include <string>
#include <tlhelp32.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#pragma comment(lib, "Rstrtmgr.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

namespace {

class RestartManagerSession final {
public:
  RestartManagerSession() noexcept {
    WCHAR sessionKey[CCH_RM_SESSION_KEY + 1]{};
    status_ = RmStartSession(&handle_, 0, sessionKey);
    started_ = status_ == ERROR_SUCCESS;
  }

  ~RestartManagerSession() {
    if (started_) {
      RmEndSession(handle_);
    }
  }

  RestartManagerSession(const RestartManagerSession &) = delete;
  RestartManagerSession &operator=(const RestartManagerSession &) = delete;

  [[nodiscard]] DWORD status() const noexcept {
    return status_;
  }
  [[nodiscard]] DWORD handle() const noexcept {
    return handle_;
  }

private:
  DWORD handle_{};
  DWORD status_{ERROR_INVALID_STATE};
  bool started_{};
};

DWORD GetAffectedProcesses(DWORD sessionHandle, std::vector<RM_PROCESS_INFO> &processes) {
  processes.clear();

  for (unsigned int attempt = 0; attempt < 3; ++attempt) {
    UINT requiredCount = 0;
    UINT availableCount = 0;
    DWORD rebootReasons = 0;

    DWORD status =
        RmGetList(sessionHandle, &requiredCount, &availableCount, nullptr, &rebootReasons);

    if (status == ERROR_SUCCESS && requiredCount == 0) {
      return ERROR_SUCCESS;
    }
    if (status != ERROR_MORE_DATA && status != ERROR_SUCCESS) {
      return status;
    }
    if (requiredCount == 0) {
      return ERROR_SUCCESS;
    }

    processes.resize(requiredCount);
    availableCount = requiredCount;
    status =
        RmGetList(sessionHandle, &requiredCount, &availableCount, processes.data(), &rebootReasons);
    if (status == ERROR_SUCCESS) {
      processes.resize(availableCount);
      return ERROR_SUCCESS;
    }
    if (status != ERROR_MORE_DATA) {
      processes.clear();
      return status;
    }
  }

  return ERROR_MORE_DATA;
}

// RM_PROCESS_INFO::AppStatus is a bit mask describing Restart Manager's
// shutdown result. RmStatusStopped/RmStatusStoppedOther means the application
// no longer holds the registered resource even if its process record remains
// visible in RmGetList. Any running/restarted/error/masked state remains blocked.
bool IsTsfResourceReleased(const RM_PROCESS_INFO &process) {
  const ULONG status = process.AppStatus;
  constexpr ULONG kStoppedFlags =
      static_cast<ULONG>(RmStatusStopped) | static_cast<ULONG>(RmStatusStoppedOther);
  constexpr ULONG kUnsafeFlags =
      static_cast<ULONG>(RmStatusRunning) | static_cast<ULONG>(RmStatusRestarted) |
      static_cast<ULONG>(RmStatusErrorOnStop) | static_cast<ULONG>(RmStatusErrorOnRestart) |
      static_cast<ULONG>(RmStatusShutdownMasked) | static_cast<ULONG>(RmStatusRestartMasked);
  return (status & kStoppedFlags) != 0 && (status & kUnsafeFlags) == 0;
}

// RmGetList can retain stopped process records after RmShutdown. Wait for the
// registered-resource status to become stopped; the caller then verifies actual
// immediate DLL deletion with DeleteSubornoTsfDlls (no reboot-delete fallback).
DWORD WaitForTsfResourcesToBeReleased(DWORD sessionHandle, std::vector<RM_PROCESS_INFO> &processes,
                                      DWORD timeoutMilliseconds) {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  for (;;) {
    const DWORD status = GetAffectedProcesses(sessionHandle, processes);
    if (status != ERROR_SUCCESS) {
      if (status != ERROR_BUSY && status != ERROR_SEM_TIMEOUT) {
        std::wcerr << L"RmGetList failed while verifying shutdown: " << status << L"\n";
        return status;
      }
    } else {
      const bool allResourcesReleased =
          std::all_of(processes.begin(), processes.end(), IsTsfResourceReleased);
      if (allResourcesReleased) {
        for (const RM_PROCESS_INFO &process : processes) {
          std::wcout << L"Restart Manager released the TSF DLL resource for " << process.strAppName
                     << L" (PID " << process.Process.dwProcessId << L", status "
                     << process.AppStatus << L").\n";
        }
        return ERROR_SUCCESS;
      }
    }

    if (GetTickCount64() >= deadline) {
      return ERROR_TIMEOUT;
    }
    Sleep(100);
  }
}

// Restart Manager must never be asked to shut down the installer,
// uninstaller, or any process that launched it. RmShutdown can otherwise
// terminate the PowerShell/console host that is synchronously waiting for
// Setup, which looks like an external runner shutdown and loses diagnostics.
DWORD GetCurrentProcessTreePids(std::unordered_set<DWORD> &processIds) {
  processIds.clear();
  DWORD currentProcessId = GetCurrentProcessId();
  processIds.insert(currentProcessId);

  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    return GetLastError();
  }

  std::unordered_map<DWORD, DWORD> parentProcessIds;
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  if (!Process32FirstW(snapshot, &entry)) {
    const DWORD error = GetLastError();
    CloseHandle(snapshot);
    return error;
  }

  do {
    parentProcessIds.emplace(entry.th32ProcessID, entry.th32ParentProcessID);
  } while (Process32NextW(snapshot, &entry));
  CloseHandle(snapshot);

  // A finite depth protects against malformed parent tables/PID reuse loops.
  for (unsigned int depth = 0; depth < 64; ++depth) {
    const auto parent = parentProcessIds.find(currentProcessId);
    if (parent == parentProcessIds.end() || parent->second == 0 ||
        parent->second == currentProcessId) {
      break;
    }
    currentProcessId = parent->second;
    if (!processIds.insert(currentProcessId).second) {
      break;
    }
  }
  return ERROR_SUCCESS;
}

DWORD FindInstallerProcessTreeUsers(const std::vector<RM_PROCESS_INFO> &affectedProcesses,
                                    std::vector<RM_PROCESS_INFO> &protectedProcesses) {
  protectedProcesses.clear();
  std::unordered_set<DWORD> processTreeIds;
  const DWORD status = GetCurrentProcessTreePids(processTreeIds);
  if (status != ERROR_SUCCESS) {
    return status;
  }

  for (const RM_PROCESS_INFO &process : affectedProcesses) {
    if (processTreeIds.contains(process.Process.dwProcessId)) {
      protectedProcesses.push_back(process);
    }
  }
  return ERROR_SUCCESS;
}

DWORD FindSubornoTsfDlls(const std::filesystem::path &directory,
                         std::vector<std::wstring> &filePaths) {
  filePaths.clear();
  std::error_code error;
  const std::filesystem::file_status directoryStatus = std::filesystem::status(directory, error);

  if (error == std::errc::no_such_file_or_directory) {
    return ERROR_SUCCESS;
  }
  if (error == std::errc::not_a_directory) {
    return ERROR_DIRECTORY;
  }
  if (error) {
    return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
  }
  if (!std::filesystem::exists(directoryStatus)) {
    return ERROR_SUCCESS;
  }
  if (!std::filesystem::is_directory(directoryStatus)) {
    return ERROR_DIRECTORY;
  }

  std::filesystem::directory_iterator iterator(directory, error);
  if (error) {
    return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
  }

  const std::filesystem::directory_iterator end;
  while (iterator != end) {
    const std::filesystem::directory_entry &entry = *iterator;
    const bool regularFile = entry.is_regular_file(error);
    if (error) {
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    }

    if (regularFile) {
      const std::wstring filename = entry.path().filename().wstring();
      // Current SubornoIME.dll plus legacy SubornoTSF*.dll from older
      // installs, so upgrades/uninstall leave no DLL behind.
      if (filename.size() >= 13 &&
          (_wcsnicmp(filename.c_str(), L"SubornoIME", 10) == 0 ||
           _wcsnicmp(filename.c_str(), L"SubornoTSF", 10) == 0) &&
          _wcsicmp(entry.path().extension().c_str(), L".dll") == 0) {
        filePaths.push_back(entry.path().native());
      }
    }

    iterator.increment(error);
    if (error) {
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    }
  }

  std::sort(filePaths.begin(), filePaths.end());
  return ERROR_SUCCESS;
}

DWORD FindSubornoResources(const std::filesystem::path &directory,
                           std::vector<std::wstring> &resourcePaths) {
  resourcePaths.clear();
  std::vector<std::wstring> dllPaths;
  DWORD status = FindSubornoTsfDlls(directory, dllPaths);
  if (status != ERROR_SUCCESS)
    return status;
  resourcePaths = std::move(dllPaths);

  const std::filesystem::path appPath = directory / L"Suborno.exe";
  std::error_code error;
  const bool appExists = std::filesystem::exists(appPath, error);
  if (error)
    return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
  if (appExists) {
    const bool appIsFile = std::filesystem::is_regular_file(appPath, error);
    if (error)
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    if (appIsFile)
      resourcePaths.push_back(appPath.native());
  }
  std::sort(resourcePaths.begin(), resourcePaths.end());
  return ERROR_SUCCESS;
}

DWORD DeleteSubornoTsfDlls(const std::filesystem::path &directory) {
  std::vector<std::wstring> filePaths;
  DWORD status = FindSubornoTsfDlls(directory, filePaths);
  if (status != ERROR_SUCCESS) {
    return status;
  }

  for (const std::wstring &filePath : filePaths) {
    std::error_code error;
    const bool removed = std::filesystem::remove(std::filesystem::path(filePath), error);
    if (error) {
      std::wcerr << L"Could not immediately delete TSF DLL: " << filePath << L" (" << error.value()
                 << L")\n";
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    }

    const bool stillExists = std::filesystem::exists(std::filesystem::path(filePath), error);
    if (error || stillExists) {
      std::wcerr << L"TSF DLL still exists after deletion attempt: " << filePath << L"\n";
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    }
    if (removed) {
      std::wcout << L"Removed Suborno TSF DLL immediately: " << filePath << L"\n";
    }
  }

  std::vector<std::wstring> remainingFiles;
  status = FindSubornoTsfDlls(directory, remainingFiles);
  if (status != ERROR_SUCCESS) {
    return status;
  }
  if (!remainingFiles.empty()) {
    std::wcerr << L"Suborno TSF DLLs remain after deletion.\n";
    return ERROR_BUSY;
  }

  return ERROR_SUCCESS;
}

// Builds a collision-free unique name in the given directory:
// <filename>.delete-<pid>-<tick>-<n>. The unique name is what may be queued
// for restart deletion; it can never match a future installed file, unlike
// the original versioned DLL name.
std::filesystem::path UniqueDeleteName(const std::filesystem::path &directory,
                                       const std::filesystem::path &filePath,
                                       unsigned int counter) {
  const std::wstring suffix = L".delete-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                              std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(counter);
  std::filesystem::path renamed = directory / filePath.filename();
  renamed += suffix;
  return renamed;
}

// The uninstaller's %TEMP% directory, or an empty path when unavailable.
std::filesystem::path TempDirectory() {
  std::vector<WCHAR> buffer(MAX_PATH + 1);
  const DWORD length = GetTempPathW(static_cast<DWORD>(buffer.size()), buffer.data());
  if (length == 0 || length >= buffer.size()) {
    return {};
  }
  return std::filesystem::path(std::wstring(buffer.data(), length));
}

// Best-effort sweep of renamed leftovers from an earlier uninstall whose
// restart has not happened yet. Files still mapped stay queued under their
// unique names; anything deletable now is removed so nothing accumulates.
void SweepRenamedLeftovers(const std::filesystem::path &directory) {
  if (directory.empty()) {
    return;
  }
  std::error_code error;
  std::filesystem::directory_iterator iterator(directory, error);
  if (error) {
    return;
  }
  const std::filesystem::directory_iterator end;
  while (iterator != end) {
    const std::filesystem::directory_entry &entry = *iterator;
    if (entry.is_regular_file(error) && !error) {
      const std::wstring filename = entry.path().filename().wstring();
      if ((_wcsnicmp(filename.c_str(), L"SubornoIME", 10) == 0 ||
           _wcsnicmp(filename.c_str(), L"SubornoTSF", 10) == 0 ||
           _wcsnicmp(filename.c_str(), L"Suborno.exe.delete-", 19) == 0 ||
           _wcsnicmp(filename.c_str(), L"SubornoTsfCleanup.exe.delete-", 29) == 0) &&
          (filename.find(L".dll.delete-") != std::wstring::npos ||
           filename.find(L".exe.delete-") != std::wstring::npos)) {
        if (DeleteFileW(entry.path().c_str())) {
          std::wcout << L"Removed renamed binary leftover: " << entry.path().native() << L"\n";
        }
      }
    }
    error.clear();
    iterator.increment(error);
    if (error) {
      return;
    }
  }
}

// Rename-aside (uninstall BUG-020/028, upgrade 2026-12-25): the TSF
// server is already unregistered, so no new process can map these
// DLLs. A mapped DLL cannot be deleted but can be renamed on the same
// volume, freeing the original name immediately.
//
// Two phases, so a failure cannot strand a half-renamed install:
// phase 1 renames every file aside (nothing deleted or queued yet);
// any rename failure renames everything back and returns, leaving the
// previous install intact for the installer's registration restore.
// Phase 2 deletes each renamed file now, or queues only its unique
// name for restart deletion.
//
// Upgrade also renames the host/cleanup executables and every asset
// file (dictionaries/lexicon are memory-mapped by typing processes
// without write sharing, so Inno could not overwrite them either),
// and renames in place first: still-running old processes resolve
// assets relative to their module directory, which must stay valid.
// Uninstall keeps %TEMP% first so the install directory ends empty.
DWORD RenameInstalledBinaries(const std::filesystem::path &directory, bool forUpgrade) {
  std::vector<std::wstring> filePaths;
  DWORD status = FindSubornoTsfDlls(directory, filePaths);
  if (status != ERROR_SUCCESS) {
    return status;
  }
  if (forUpgrade) {
    std::error_code error;
    std::filesystem::recursive_directory_iterator iterator(directory, error);
    if (error && error != std::errc::no_such_file_or_directory) {
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    }
    const std::filesystem::recursive_directory_iterator end;
    while (!error && iterator != end) {
      const std::filesystem::directory_entry &entry = *iterator;
      if (entry.is_regular_file(error) && !error) {
        const std::wstring filename = entry.path().filename().wstring();
        const bool isUninstallerFile = _wcsnicmp(filename.c_str(), L"unins", 5) == 0;
        const bool isRenamedLeftover = filename.find(L".delete-") != std::wstring::npos;
        if (!isUninstallerFile && !isRenamedLeftover &&
            std::find(filePaths.begin(), filePaths.end(), entry.path().native()) ==
                filePaths.end()) {
          filePaths.push_back(entry.path().native());
        }
      }
      error.clear();
      iterator.increment(error);
    }
    std::sort(filePaths.begin(), filePaths.end());
  }

  SweepRenamedLeftovers(directory);
  SweepRenamedLeftovers(TempDirectory());
  SweepRenamedLeftovers(directory.parent_path());

  struct RenamedFile {
    std::filesystem::path original;
    std::filesystem::path renamed;
  };
  std::vector<RenamedFile> renamedFiles;
  unsigned int counter = 0;

  // Phase 1: rename everything aside. On any failure, rename back.
  for (const std::wstring &filePath : filePaths) {
    const std::filesystem::path original(filePath);
    std::vector<std::filesystem::path> destinations;
    if (forUpgrade) {
      // In place first: module-relative asset paths of still-running
      // old processes stay valid, and the unique name cannot collide
      // with the new file installed under the original name.
      destinations.push_back(original.parent_path());
    } else {
      const std::filesystem::path tempDirectory = TempDirectory();
      if (!tempDirectory.empty()) {
        destinations.push_back(tempDirectory);
      }
      if (!directory.parent_path().empty()) {
        destinations.push_back(directory.parent_path());
      }
      destinations.push_back(directory);
    }

    std::filesystem::path renamed;
    bool renamedOk = false;
    DWORD renameError = ERROR_SUCCESS;
    for (const std::filesystem::path &destination : destinations) {
      for (unsigned int attempt = 0; attempt < 16 && !renamedOk; ++attempt) {
        renamed = UniqueDeleteName(destination, original, counter++);
        std::error_code error;
        if (std::filesystem::exists(renamed, error)) {
          continue;
        }
        // MoveFileExW without REPLACE_EXISTING or COPY_ALLOWED: a mapped
        // image can be renamed on the same volume even though it cannot be
        // deleted. Cross-volume moves fail with ERROR_NOT_SAME_DEVICE and
        // fall through to the next destination.
        renamedOk = MoveFileExW(original.c_str(), renamed.c_str(), 0) != FALSE;
        if (!renamedOk) {
          renameError = GetLastError();
          if (renameError != ERROR_ALREADY_EXISTS && renameError != ERROR_FILE_EXISTS) {
            break;
          }
        }
      }
      if (renamedOk) {
        break;
      }
    }
    if (!renamedOk) {
      std::wcerr << L"Could not rename installed file aside: " << filePath << L" (" << renameError
                 << L"); renaming everything back.\n";
      for (const RenamedFile &done : renamedFiles) {
        if (!MoveFileExW(done.renamed.c_str(), done.original.c_str(), 0)) {
          std::wcerr << L"Could not rename back: " << done.original.native() << L"\n";
        }
      }
      return renameError == ERROR_SUCCESS ? ERROR_ACCESS_DENIED : renameError;
    }
    std::wcout << L"Renamed installed file aside: " << filePath << L" -> " << renamed.native()
               << L"\n";
    renamedFiles.push_back({original, renamed});
  }

  // Phase 2: delete now when possible, else queue the unique name.
  for (const RenamedFile &file : renamedFiles) {
    bool removedImmediately = false;
    const unsigned int deleteAttempts = forUpgrade ? 3U : 20U;
    for (unsigned int attempt = 0; attempt < deleteAttempts && !removedImmediately; ++attempt) {
      removedImmediately = DeleteFileW(file.renamed.c_str()) != FALSE;
      if (!removedImmediately) {
        Sleep(100);
      }
    }
    if (removedImmediately) {
      std::wcout << L"Removed renamed file immediately: " << file.renamed.native() << L"\n";
      continue;
    }
    // Still mapped by a running process. Queue only the unique name,
    // and only outside the install directory: a pending entry inside
    // {app} makes the next Inno Setup demand a restart ("previous
    // program removal was not completed", PC screenshot 2026-12-25).
    // In-place leftovers are swept by the next upgrade/uninstall
    // instead -- no restart is ever required to update or reinstall.
    if (file.renamed.parent_path() == directory ||
        file.renamed.parent_path().parent_path() == directory) {
      std::wcout << L"Renamed file left for later sweep, no restart queued: "
                 << file.renamed.native() << L"\n";
      continue;
    }
    if (!MoveFileExW(file.renamed.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
      const DWORD error = GetLastError();
      std::wcerr << L"Could not queue renamed file for restart deletion: " << file.renamed.native()
                 << L" (" << error << L")\n";
      return error == ERROR_SUCCESS ? ERROR_ACCESS_DENIED : error;
    }
    std::wcout << L"Queued renamed file for deletion at next restart: " << file.renamed.native()
               << L"\n";
  }

  // Verify the contract: nothing remains under an original name.
  for (const RenamedFile &file : renamedFiles) {
    std::error_code error;
    if (std::filesystem::exists(file.original, error) && !error) {
      std::wcerr << L"Installed file remains under original name after rename: "
                 << file.original.native() << L"\n";
      return ERROR_BUSY;
    }
  }
  return ERROR_SUCCESS;
}

std::wstring FormatAffectedProcesses(const std::vector<RM_PROCESS_INFO> &processes) {
  std::wstring output;
  for (const RM_PROCESS_INFO &process : processes) {
    if (!output.empty()) {
      output += L"\r\n";
    }
    output += L"* ";
    output += process.strAppName[0] != L'\0' ? process.strAppName : L"Unknown application";
    output += L" (PID ";
    output += std::to_wstring(process.Process.dwProcessId);
    output += L", Restart Manager app type ";
    output += std::to_wstring(static_cast<unsigned int>(process.ApplicationType));
    output += L", app status ";
    output += std::to_wstring(static_cast<unsigned int>(process.AppStatus));
    output += L")";
  }
  return output;
}

int CloseTsfDllUsers(const std::filesystem::path &directory, bool silent, bool gracefulOnly) {
  std::vector<std::wstring> resourcePaths;
  const DWORD enumerationStatus = FindSubornoResources(directory, resourcePaths);
  if (enumerationStatus != ERROR_SUCCESS) {
    std::wcerr << L"Could not safely enumerate Suborno application/TSF resources: "
               << enumerationStatus << L"\n";
    return static_cast<int>(enumerationStatus);
  }
  if (resourcePaths.empty()) {
    return ERROR_SUCCESS;
  }

  RestartManagerSession session;
  if (session.status() != ERROR_SUCCESS) {
    std::wcerr << L"RmStartSession failed: " << session.status() << L"\n";
    return static_cast<int>(session.status());
  }

  std::vector<LPCWSTR> registeredPaths;
  registeredPaths.reserve(resourcePaths.size());
  for (const std::wstring &path : resourcePaths) {
    registeredPaths.push_back(path.c_str());
  }

  DWORD status = RmRegisterResources(session.handle(), static_cast<UINT>(registeredPaths.size()),
                                     registeredPaths.data(), 0, nullptr, 0, nullptr);
  if (status != ERROR_SUCCESS) {
    std::wcerr << L"RmRegisterResources failed: " << status << L"\n";
    return static_cast<int>(status);
  }

  std::vector<RM_PROCESS_INFO> affectedProcesses;
  status = GetAffectedProcesses(session.handle(), affectedProcesses);
  if (status != ERROR_SUCCESS) {
    std::wcerr << L"RmGetList failed: " << status << L"\n";
    return static_cast<int>(status);
  }
  if (affectedProcesses.empty()) {
    return ERROR_SUCCESS;
  }

  std::wcout << L"Applications currently using Suborno app/TSF files:\n"
             << FormatAffectedProcesses(affectedProcesses) << L"\n";

  // Silent setup/uninstall must never request shutdown of another process.
  // A caller can be a CI runner, console host, or application containing the
  // TSF DLL. Fail closed and let the caller retry after closing text apps.
  if (silent) {
    std::wcerr << L"Silent cleanup will not shut down any application. "
                  L"Close the listed applications and retry. No files or "
                  L"registrations have been changed:\n"
               << FormatAffectedProcesses(affectedProcesses) << L"\n";
    return ERROR_BUSY;
  }

  // Every mode that calls RmShutdown must protect the current launcher
  // process tree. This includes --graceful-only: closing a console/window
  // host that owns the waiting PowerShell/Actions process cancels the runner
  // before uninstall/reinstall assertions can execute.
  std::vector<RM_PROCESS_INFO> protectedProcesses;
  status = FindInstallerProcessTreeUsers(affectedProcesses, protectedProcesses);
  if (status != ERROR_SUCCESS) {
    std::wcerr << L"Could not safely inspect the installer process tree: " << status << L"\n";
    return static_cast<int>(status);
  }
  if (!protectedProcesses.empty()) {
    std::wcerr << L"Refusing graceful shutdown because an affected TSF user "
                  L"belongs to the Setup/Uninstall launch chain. No process "
                  L"was closed; retry from a separate process/session:\n"
               << FormatAffectedProcesses(protectedProcesses) << L"\n";
    return ERROR_BUSY;
  }

  // First ask applications to close normally so users can save their work.
  status = RmShutdown(session.handle(), 0, nullptr);
  std::wcerr << L"RmShutdown returned status: " << status << L"\n";
  if (status != ERROR_SUCCESS && status != ERROR_FAIL_SHUTDOWN) {
    std::wcerr << L"Graceful RmShutdown failed: " << status << L"\n";
  }

  status = WaitForTsfResourcesToBeReleased(session.handle(), affectedProcesses, 5000);
  if (status != ERROR_SUCCESS && status != ERROR_TIMEOUT) {
    std::wcerr << L"Could not verify TSF DLL users after graceful shutdown: " << status << L"\n";
    return static_cast<int>(status);
  }
  if (status == ERROR_SUCCESS) {
    // RmGetList may retain records with RmStatusStopped. The wait helper has
    // verified every listed application no longer holds the registered DLL.
    return ERROR_SUCCESS;
  }
  if (gracefulOnly) {
    std::wcerr << L"Graceful-only cleanup could not release every TSF DLL resource. "
                  L"No application was force-closed:\n"
               << FormatAffectedProcesses(affectedProcesses) << L"\n";
    return ERROR_BUSY;
  }
  std::wcerr << L"Graceful shutdown did not release all Suborno TSF DLL resources "
                L"within 5 seconds. Remaining active processes:\n"
             << FormatAffectedProcesses(affectedProcesses) << L"\n";

  std::wstring prompt = L"Some applications are still using Suborno's keyboard service:\r\n\r\n";
  prompt += FormatAffectedProcesses(affectedProcesses);
  prompt += L"\r\n\r\nSave any open documents first.\r\n"
            L"\r\n"
            L"Yes: Force-close the remaining applications and continue uninstall.\r\n"
            L"No: Cancel uninstall so you can close them manually.\r\n\r\n"
            L"Force-closing may discard unsaved work.";

  const int choice = MessageBoxW(nullptr, prompt.c_str(), L"Suborno - Close applications",
                                 MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TASKMODAL);
  if (choice != IDYES) {
    return ERROR_CANCELLED;
  }

  // Re-check the process tree immediately before any approved force close.
  status = FindInstallerProcessTreeUsers(affectedProcesses, protectedProcesses);
  if (status != ERROR_SUCCESS || !protectedProcesses.empty()) {
    std::wcerr << L"Refusing to force-close the Setup/Uninstall launch chain. "
               << L"Close the listed application and retry:\n"
               << FormatAffectedProcesses(protectedProcesses) << L"\n";
    return status == ERROR_SUCCESS ? ERROR_BUSY : static_cast<int>(status);
  }

  status = RmShutdown(session.handle(), RmForceShutdown, nullptr);
  if (status != ERROR_SUCCESS && status != ERROR_FAIL_SHUTDOWN) {
    std::wcerr << L"Forced RmShutdown failed: " << status << L"\n";
  }

  status = WaitForTsfResourcesToBeReleased(session.handle(), affectedProcesses, 5000);
  if (status != ERROR_SUCCESS) {
    std::wcerr << L"Windows did not release every TSF DLL resource after the "
                  L"approved forced shutdown:\n"
               << FormatAffectedProcesses(affectedProcesses) << L"\n";
    return status == ERROR_TIMEOUT ? ERROR_BUSY : static_cast<int>(status);
  }

  return ERROR_SUCCESS;
}

// Uninstall restore for the default input method. While installed, Suborno
// sets itself as the user's default input method (InstallLayoutOrTip
// (classicList, 0) then SetDefaultLayoutOrTip(exact profile, 0)) so
// per-app mode starts new app threads on its profile.
// Before doing so it captures the previous default item once in
// HKCU\Software\Suborno\PreviousDefaultInputMethod and the complete
// enumerated configuration in PreviousInputConfiguration (REG_MULTI_SZ).
// Uninstall rebuilds the complete captured configuration as one
// semicolon-separated InstallLayoutOrTip list (REG_MULTI_SZ is only the
// backup serialization format), then restores the captured default with
// SetDefaultLayoutOrTip. Items are never re-installed one by one: a
// partial list could replace the user's whole configuration. Only when nothing was captured (or the
// captured item can no longer be enabled, e.g. that IME was removed) does it fall back to the US
// layout -- that is documented exceptional recovery, NOT a restore of the user's earlier
// configuration, and it is logged as such. Forcing US unconditionally would not be a restore. The
// Suborno TIP is disabled with ILOT_UNINSTALL (0x00000001, documented as the same as ILOT_DISABLED)
// after a replacement default is in place, so the default never points at
// a removed text service. psz uses the documented InstallLayoutOrTip
// format "0x<LangID>:{CLSID}{ProfileGUID}" or "0x<LangID>:0x<KLID>"; the
// flags are not in a public header, so they are defined here. input.dll is
// loaded by full System32 path (DLL search-order safety).
// Dynamic REG_SZ read: a fixed 192-wchar buffer silently failed
// (ERROR_MORE_DATA) on a longer stored value, which the override
// restore below then misread as "nothing captured" and deleted the
// user's InputMethodOverride instead of restoring it. It also left
// _wcsicmp/wcslen scanning a buffer with no guaranteed NUL inside the
// returned byte count. This helper sizes from the registry, caps at
// 64 KiB like the captured-configuration reader, parses strictly
// inside the bytes actually returned, and distinguishes absent from
// unreadable so callers never delete on a read failure.
struct RegistryStringValue {
  enum class Status { Found, Absent, Error };
  Status status = Status::Error;
  std::wstring value;
};

RegistryStringValue ReadRegistryStringValue(const wchar_t *subKey, const wchar_t *valueName) {
  RegistryStringValue result;
  HKEY key = nullptr;
  const LONG openStatus = RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &key);
  if (openStatus == ERROR_FILE_NOT_FOUND) {
    result.status = RegistryStringValue::Status::Absent;
    return result;
  }
  if (openStatus != ERROR_SUCCESS) {
    return result;
  }
  for (int attempt = 0; attempt < 3; ++attempt) {
    DWORD type = 0;
    DWORD bytes = 0;
    const LONG sizeStatus = RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &bytes);
    if (sizeStatus == ERROR_FILE_NOT_FOUND) {
      result.status = RegistryStringValue::Status::Absent;
      break;
    }
    if (sizeStatus != ERROR_SUCCESS || type != REG_SZ || bytes > 64 * 1024) {
      break;
    }
    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    DWORD returnedBytes = bytes;
    const LONG readStatus = RegQueryValueExW(
        key, valueName, nullptr, &type, reinterpret_cast<BYTE *>(buffer.data()), &returnedBytes);
    if (readStatus == ERROR_MORE_DATA) {
      continue; // Value grew between the two queries; re-size and retry.
    }
    if (readStatus == ERROR_FILE_NOT_FOUND) {
      result.status = RegistryStringValue::Status::Absent;
      break;
    }
    if (readStatus != ERROR_SUCCESS || type != REG_SZ || returnedBytes > bytes) {
      break;
    }
    const wchar_t *const begin = buffer.data();
    const wchar_t *const end = begin + returnedBytes / sizeof(wchar_t);
    const wchar_t *const terminator = std::find(begin, end, L'\0');
    // Non-NUL data after the first terminator is a malformed REG_SZ;
    // refuse it instead of guessing which part the user meant.
    if (std::any_of(terminator, end, [](wchar_t ch) { return ch != L'\0'; })) {
      break;
    }
    result.value.assign(begin, terminator);
    result.status = RegistryStringValue::Status::Found;
    break;
  }
  RegCloseKey(key);
  return result;
}

std::wstring CapturedPreviousDefaultInputMethod() {
  const RegistryStringValue captured =
      ReadRegistryStringValue(L"Software\\Suborno", L"PreviousDefaultInputMethod");
  if (captured.status != RegistryStringValue::Status::Found) {
    return {};
  }
  const std::wstring &value = captured.value;
  // A captured value names one item; reject a list or whitespace rather
  // than letting a tampered registry value enable extra input methods.
  if (value.size() < 8 || value.find_first_of(L"; \t\r\n") != std::wstring::npos ||
      value.find(L':') == std::wstring::npos) {
    return {};
  }
  return value;
}

// Complete captured configuration items (validated one by one; a tampered
// value cannot smuggle extra items past the per-item checks).
std::vector<std::wstring> CapturedPreviousInputConfiguration() {
  std::vector<std::wstring> items;
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, KEY_READ, &key) != ERROR_SUCCESS) {
    return items;
  }
  DWORD type = 0;
  DWORD bytes = 0;
  if (RegQueryValueExW(key, L"PreviousInputConfiguration", nullptr, &type, nullptr, &bytes) ==
          ERROR_SUCCESS &&
      type == REG_MULTI_SZ && bytes > sizeof(wchar_t) && bytes <= 64 * 1024) {
    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
    DWORD returnedBytes = bytes;
    if (RegQueryValueExW(key, L"PreviousInputConfiguration", nullptr, &type,
                         reinterpret_cast<BYTE *>(buffer.data()),
                         &returnedBytes) == ERROR_SUCCESS &&
        type == REG_MULTI_SZ && returnedBytes <= bytes) {
      // Parse strictly inside the byte count the second query actually
      // returned: the value may have changed between the two queries, and a
      // malformed or tampered REG_MULTI_SZ is not guaranteed to be
      // double-null terminated. Scanning with wcslen() would rely on the
      // spare zero-initialized element past the data instead of an explicit
      // end bound. A trailing fragment without its own null terminator
      // inside the returned bytes is incomplete, so it is discarded rather
      // than trusted as an item; complete items before it are still kept.
      // An odd byte count likewise drops the incomplete final wchar_t.
      const wchar_t *const end = buffer.data() + returnedBytes / sizeof(wchar_t);
      for (const wchar_t *p = buffer.data(); p < end && *p != L'\0';) {
        const wchar_t *const terminator = std::find(p, end, L'\0');
        if (terminator == end) {
          break;
        }
        std::wstring value(p, terminator);
        if (value.size() >= 8 && value.find_first_of(L"; \t\r\n") == std::wstring::npos &&
            value.find(L':') != std::wstring::npos) {
          items.push_back(value);
        }
        p = terminator + 1;
      }
    }
  }
  RegCloseKey(key);
  return items;
}

void ClearCapturedPreviousDefaultInputMethod() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, KEY_WRITE, &key) == ERROR_SUCCESS) {
    RegDeleteValueW(key, L"PreviousDefaultInputMethod");
    RegDeleteValueW(key, L"PreviousDefaultInputMethodOverride");
    RegDeleteValueW(key, L"PreviousDefaultInputMethodOverrideAbsent");
    RegDeleteValueW(key, L"PreviousInputConfiguration");
    // Reinstall of the same version must run its one install-moment
    // session activation again.
    RegDeleteValueW(key, L"SessionActivatedGeneration");
    RegDeleteValueW(key, L"InstallSessionActivationPending");
    RegCloseKey(key);
  }
}

// Current enumerated configuration, used only when the captured
// configuration is empty. InstallLayoutOrTip with a list replaces the
// user's whole input configuration, so a US-only (or previous-only)
// list built from an empty capture would silently delete every other
// layout/IME the user has. Preserving the currently enumerated,
// verified-enabled items (minus Suborno itself) keeps the replacement
// list complete; when enumeration cannot be trusted the caller must
// not call InstallLayoutOrTip at all and must keep the capture.
struct LayoutOrTipProfile {
  DWORD dwProfileType = 0;
  LANGID langid = 0;
  CLSID clsid{};
  GUID guidProfile{};
  GUID catid{};
  DWORD dwSubstituteLayout = 0;
  DWORD dwFlags = 0;
  WCHAR szId[MAX_PATH] = {};
};

constexpr DWORD kLotDisabled = 0x0002;
constexpr GUID kSubornoClsid = {
    0x7e4a2d19, 0x5b3c, 0x489f, {0x9a, 0x14, 0xc2, 0xe8, 0xf1, 0xa0, 0x7b, 0x32}};
constexpr GUID kSubornoProfileGuid = {
    0x8c1f4a20, 0x6d4e, 0x4b12, {0x8f, 0x21, 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0x01}};

// Documented InstallLayoutOrTip item string for one enumerated profile:
// "0x<LangID>:{CLSID}{ProfileGUID}" for a TIP, "0x<LangID>:0x<KLID>" for
// a keyboard layout (KLID parsed from szId, which appears as a bare
// KLID, a 0x-prefixed KLID, or a full item string). Empty when the
// profile cannot be named safely; the caller then fails closed instead
// of rewriting the configuration without that item.
std::wstring FormatEnumeratedItem(const LayoutOrTipProfile &profile) {
  const GUID nullGuid{};
  std::array<wchar_t, 192> item{};
  int written = 0;
  if (!IsEqualGUID(profile.clsid, nullGuid) && !IsEqualGUID(profile.guidProfile, nullGuid)) {
    std::array<wchar_t, 64> clsidText{};
    std::array<wchar_t, 64> profileText{};
    if (StringFromGUID2(profile.clsid, clsidText.data(), static_cast<int>(clsidText.size())) <= 0 ||
        StringFromGUID2(profile.guidProfile, profileText.data(),
                        static_cast<int>(profileText.size())) <= 0) {
      return {};
    }
    written = _snwprintf_s(item.data(), item.size(), _TRUNCATE, L"0x%04X:%s%s", profile.langid,
                           clsidText.data(), profileText.data());
  } else {
    // szId forms in the wild: bare KLID ("00000409"), 0x-prefixed KLID,
    // and full item strings with or without 0x prefixes
    // ("0x0409:0x00000409", "0409:00000409" -- the form EnumEnabledLayoutOrTip
    // actually returned on the CI runner, CI 51697109281 CaptureDiag:
    // rejecting it emptied the verified set and capture never ran at
    // provision). Any colon separates LANGID from KLID; take the KLID.
    const wchar_t *id = profile.szId;
    if (const wchar_t *colon = wcschr(id, L':'); colon != nullptr) {
      id = colon + 1;
    }
    if (id[0] == L'0' && (id[1] == L'x' || id[1] == L'X')) {
      id += 2;
    }
    DWORD layoutId = 0;
    size_t digits = 0;
    for (const wchar_t *p = id; *p != L'\0' && digits < 8; ++p) {
      DWORD digit = 0;
      if (*p >= L'0' && *p <= L'9') {
        digit = static_cast<DWORD>(*p - L'0');
      } else if (*p >= L'a' && *p <= L'f') {
        digit = static_cast<DWORD>(*p - L'a') + 10;
      } else if (*p >= L'A' && *p <= L'F') {
        digit = static_cast<DWORD>(*p - L'A') + 10;
      } else {
        return {};
      }
      layoutId = (layoutId << 4) | digit;
      ++digits;
    }
    if (digits == 0 || layoutId == 0 || id[digits] != L'\0') {
      return {};
    }
    written = _snwprintf_s(item.data(), item.size(), _TRUNCATE, L"0x%04X:0x%08X",
                           static_cast<unsigned int>(profile.langid),
                           static_cast<unsigned int>(layoutId));
  }
  return written > 0 ? std::wstring(item.data(), static_cast<size_t>(written)) : std::wstring{};
}

struct EnumeratedConfiguration {
  bool enumerated = false;
  bool subornoEnumerated = false;
  std::vector<std::wstring> items;
};

// EnumEnabledLayoutOrTip may return every IME of a language even when
// only one is enabled (Microsoft caveat), so each keyboard TIP is
// verified with IsEnabledLanguageProfile before it may enter the
// preserved list; a failed query fails the whole enumeration rather
// than risk dropping (or newly enabling) an item. Non-keyboard TIPs
// (handwriting, speech) are not input methods and are excluded.
EnumeratedConfiguration EnumerateCurrentInputConfiguration(HMODULE inputDll) {
  EnumeratedConfiguration result;
  using EnumEnabledFn = UINT(WINAPI *)(LPCWSTR, LPCWSTR, LPCWSTR, LayoutOrTipProfile *, UINT);
  const auto enumEnabled =
      reinterpret_cast<EnumEnabledFn>(GetProcAddress(inputDll, "EnumEnabledLayoutOrTip"));
  if (enumEnabled == nullptr) {
    return result;
  }
  const UINT count = enumEnabled(nullptr, nullptr, nullptr, nullptr, 0);
  if (count == 0 || count > 256) {
    return result;
  }
  std::vector<LayoutOrTipProfile> profiles(count);
  const UINT copied = enumEnabled(nullptr, nullptr, nullptr, profiles.data(), count);
  if (copied == 0 || copied > count) {
    return result;
  }
  profiles.resize(copied);

  const HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool mustUninitialize = SUCCEEDED(initHr);
  if (FAILED(initHr) && initHr != RPC_E_CHANGED_MODE) {
    return result;
  }
  ITfInputProcessorProfiles *tsfProfiles = nullptr;
  const HRESULT createHr =
      CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITfInputProcessorProfiles, reinterpret_cast<void **>(&tsfProfiles));
  if (FAILED(createHr) || tsfProfiles == nullptr) {
    if (mustUninitialize) {
      CoUninitialize();
    }
    return result;
  }

  const GUID nullGuid{};
  bool trustworthy = true;
  for (const LayoutOrTipProfile &profile : profiles) {
    if ((profile.dwFlags & kLotDisabled) != 0) {
      continue;
    }
    if (IsEqualCLSID(profile.clsid, kSubornoClsid) &&
        IsEqualGUID(profile.guidProfile, kSubornoProfileGuid)) {
      result.subornoEnumerated = true;
      continue;
    }
    if (!IsEqualGUID(profile.clsid, nullGuid) && !IsEqualGUID(profile.guidProfile, nullGuid)) {
      if (!IsEqualGUID(profile.catid, GUID_TFCAT_TIP_KEYBOARD)) {
        continue;
      }
      BOOL enabled = FALSE;
      if (FAILED(tsfProfiles->IsEnabledLanguageProfile(profile.clsid, profile.langid,
                                                       profile.guidProfile, &enabled))) {
        trustworthy = false;
        break;
      }
      if (enabled == FALSE) {
        continue;
      }
    }
    const std::wstring item = FormatEnumeratedItem(profile);
    if (item.empty()) {
      trustworthy = false;
      break;
    }
    const bool duplicate = std::any_of(result.items.begin(), result.items.end(),
                                       [&item](const std::wstring &existing) {
                                         return _wcsicmp(existing.c_str(), item.c_str()) == 0;
                                       });
    if (!duplicate) {
      result.items.push_back(item);
    }
  }
  tsfProfiles->Release();
  if (mustUninitialize) {
    CoUninitialize();
  }
  result.enumerated = trustworthy;
  if (!trustworthy) {
    result.items.clear();
  }
  return result;
}

DWORD RestoreDefaultInputMethod() {
  constexpr DWORD kIlotUninstall = 0x00000001;
  constexpr wchar_t kSubornoTip[] = L"0x0845:{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
                                    L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}";
  constexpr wchar_t kStaleSubornoTip[] = L"0x0409:{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
                                         L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}";
  constexpr wchar_t kUsLayout[] = L"0x0409:0x00000409";

  WCHAR systemDirectory[MAX_PATH]{};
  const UINT length = GetSystemDirectoryW(systemDirectory, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) {
    return ERROR_PATH_NOT_FOUND;
  }
  const std::wstring inputDllPath = std::wstring(systemDirectory, length) + L"\\input.dll";
  const HMODULE inputDll =
      LoadLibraryExW(inputDllPath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (inputDll == nullptr) {
    return GetLastError();
  }
  using InstallLayoutOrTipFn = BOOL(WINAPI *)(LPCWSTR, DWORD);
  const auto installLayoutOrTip =
      reinterpret_cast<InstallLayoutOrTipFn>(GetProcAddress(inputDll, "InstallLayoutOrTip"));
  const auto setDefaultLayoutOrTip =
      reinterpret_cast<InstallLayoutOrTipFn>(GetProcAddress(inputDll, "SetDefaultLayoutOrTip"));
  DWORD result = ERROR_PROC_NOT_FOUND;
  std::vector<std::wstring> captured = CapturedPreviousInputConfiguration();
  const std::wstring previous = CapturedPreviousDefaultInputMethod();
  // The restore list must never reinstall the product being
  // uninstalled: a capture taken after Suborno became default (or the
  // empty-capture enumeration fallback below, which sees the current
  // configuration including Suborno) would otherwise put the TIP back
  // and the later ILOT_UNINSTALL then has to remove the item the same
  // call just installed as part of the complete list.
  const auto isSubornoItem = [](const std::wstring &item) {
    return item.find(L"{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}") != std::wstring::npos;
  };
  captured.erase(std::remove_if(captured.begin(), captured.end(), isSubornoItem), captured.end());
  bool listReplacementSafe = true;
  if (captured.empty()) {
    // Empty capture: a list built from nothing but the previous/US item
    // would replace the user's whole input configuration. Preserve the
    // currently enumerated configuration instead. If enumeration cannot
    // be trusted (or shows neither Suborno nor any other item, which
    // cannot be the real configuration), list replacement is unsafe --
    // but aborting the whole restore there left the Suborno TIP in the
    // language list after uninstall with no evidence written
    // (CI 51693205779, exit 1627). Skipping only the list replacement
    // destroys nothing: the user's other items stay installed, the
    // default is pointed at the previous/US item, and the Suborno TIP
    // is still disabled below. The one safe empty case is a
    // configuration containing only Suborno: nothing else exists to lose.
    const EnumeratedConfiguration current = EnumerateCurrentInputConfiguration(inputDll);
    if (!current.enumerated || (current.items.empty() && !current.subornoEnumerated)) {
      listReplacementSafe = false;
      std::wcerr << L"Warning: captured input configuration is empty and the current "
                    L"configuration could not be enumerated for preservation; "
                    L"skipping list replacement, still disabling the Suborno TIP.\n";
    } else {
      captured = current.items;
      captured.erase(std::remove_if(captured.begin(), captured.end(), isSubornoItem),
                     captured.end());
      std::wcout << L"Captured input configuration was empty; preserving " << captured.size()
                 << L" currently enumerated item(s) in the restore list.\n";
    }
  }
  if (installLayoutOrTip != nullptr && setDefaultLayoutOrTip != nullptr) {
    const auto joinItems = [](const std::vector<std::wstring> &items, const std::wstring &extra) {
      std::wstring list;
      for (const std::wstring &item : items) {
        if (!list.empty()) {
          list.push_back(L';');
        }
        list += item;
      }
      if (!extra.empty() && std::find(items.begin(), items.end(), extra) == items.end()) {
        if (!list.empty()) {
          list.push_back(L';');
        }
        list += extra;
      }
      return list;
    };
    // With no captured/enumerated items the list call is skipped
    // entirely (it would replace the whole configuration with one
    // item); pointing the default at an already-installed item and
    // disabling Suborno below is the non-destructive remainder.
    const bool installList = !captured.empty();
    BOOL restored = FALSE;
    if (!previous.empty()) {
      // Complete intended configuration in one call, then pinpoint the
      // captured default. An API TRUE alone is not acceptance, but the
      // uninstaller has no TSF thread context for GetActiveProfile; the
      // next sign-in/app start is the runtime verification.
      const std::wstring classicList = joinItems(captured, previous);
      restored = (!installList || installLayoutOrTip(classicList.c_str(), 0) != FALSE) &&
                         setDefaultLayoutOrTip(previous.c_str(), 0) != FALSE
                     ? TRUE
                     : FALSE;
    }
    if (restored == FALSE) {
      // Exceptional recovery only: no captured default (or it can no
      // longer be enabled). This is not a restore of the user's previous
      // configuration and must not be reported as one. Any captured items
      // are still preserved in the complete list.
      std::wcerr << L"Warning: no captured previous default input method; exceptional "
                    L"recovery to the US layout (not a configuration restore).\n";
      const std::wstring classicList = joinItems(captured, kUsLayout);
      restored = (!installList || installLayoutOrTip(classicList.c_str(), 0) != FALSE) &&
                         setDefaultLayoutOrTip(kUsLayout, 0) != FALSE
                     ? TRUE
                     : FALSE;
    }
    // Restore the captured default-input-method override only if it
    // still points at Suborno (a later deliberate user choice is never
    // touched). Every write/delete is verified by readback: an API
    // success alone is not acceptance, and a failed restore must keep
    // the capture for a retry instead of reporting success and then
    // clearing the only copy of the user's previous value.
    bool overrideRestored = false;
    {
      constexpr wchar_t kProfileKey[] = L"Control Panel\\International\\User Profile";
      constexpr wchar_t kSubornoOverride[] = L"0845:{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
                                             L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}";
      const RegistryStringValue current =
          ReadRegistryStringValue(kProfileKey, L"InputMethodOverride");
      if (current.status == RegistryStringValue::Status::Absent ||
          (current.status == RegistryStringValue::Status::Found &&
           _wcsicmp(current.value.c_str(), kSubornoOverride) != 0)) {
        overrideRestored = true; // Absent, or the user's own later choice.
      } else if (current.status == RegistryStringValue::Status::Found) {
        const RegistryStringValue previousOverride =
            ReadRegistryStringValue(L"Software\\Suborno", L"PreviousDefaultInputMethodOverride");
        const bool previousUsable =
            previousOverride.status == RegistryStringValue::Status::Found &&
            previousOverride.value.size() >= 8 &&
            previousOverride.value.find_first_of(L"; \t\r\n") == std::wstring::npos &&
            previousOverride.value.find(L':') != std::wstring::npos &&
            _wcsicmp(previousOverride.value.c_str(), kSubornoOverride) != 0;
        if (previousOverride.status == RegistryStringValue::Status::Error) {
          // Capture exists but is unreadable: deleting the override
          // would destroy the restore path. Fail, keep the capture.
          std::wcerr << L"Warning: captured previous default-input-method override is "
                        L"unreadable; leaving InputMethodOverride untouched for retry.\n";
        } else if (previousUsable) {
          overrideRestored =
              RegSetKeyValueW(HKEY_CURRENT_USER, kProfileKey, L"InputMethodOverride", REG_SZ,
                              previousOverride.value.c_str(),
                              static_cast<DWORD>((previousOverride.value.size() + 1) *
                                                 sizeof(wchar_t))) == ERROR_SUCCESS &&
              ReadRegistryStringValue(kProfileKey, L"InputMethodOverride").value ==
                  previousOverride.value;
        } else {
          // Nothing restorable was captured (the Absent marker, an
          // empty/invalid capture, or no capture at all): remove the
          // override so it cannot keep pointing at the uninstalled
          // Suborno TIP; Windows then falls back to the restored
          // default item above (captured previous, else US layout).
          const LONG deleteStatus =
              RegDeleteKeyValueW(HKEY_CURRENT_USER, kProfileKey, L"InputMethodOverride");
          const RegistryStringValue after =
              ReadRegistryStringValue(kProfileKey, L"InputMethodOverride");
          overrideRestored =
              (deleteStatus == ERROR_SUCCESS || deleteStatus == ERROR_FILE_NOT_FOUND) &&
              (after.status == RegistryStringValue::Status::Absent ||
               (after.status == RegistryStringValue::Status::Found && after.value.empty()));
        }
      }
      // current.status == Error: unreadable override is left untouched
      // and overrideRestored stays false, so the capture survives.
    }
    const BOOL disabled = installLayoutOrTip(kSubornoTip, kIlotUninstall);
    {
      const std::wstring evidence = L"disabled=" + std::to_wstring(disabled != FALSE ? 1 : 0) +
                                    L" restored=" + std::to_wstring(restored != FALSE ? 1 : 0) +
                                    L" overrideRestored=" +
                                    std::to_wstring(overrideRestored ? 1 : 0) + L" captured=" +
                                    std::to_wstring(captured.size()) + L" listSafe=" +
                                    std::to_wstring(listReplacementSafe ? 1 : 0) + L" previous=" +
                                    (previous.empty() ? std::wstring(L"<none>") : previous);
      RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"RestoreDefaultEvidence", REG_SZ,
                      evidence.c_str(),
                      static_cast<DWORD>((evidence.size() + 1) * sizeof(wchar_t)));
    }
    std::wcout << L"Restore-default evidence: disabled=" << (disabled != FALSE ? 1 : 0)
               << L" restored=" << (restored != FALSE ? 1 : 0) << L" overrideRestored="
               << (overrideRestored ? 1 : 0) << L" captured=" << captured.size() << L" previous="
               << (previous.empty() ? L"<none>" : previous) << L"\n";
    // Also disable any stale 0x0409 item from older builds.
    installLayoutOrTip(kStaleSubornoTip, kIlotUninstall);
    // Success is the uninstall contract: TIP disabled and override no
    // longer pointing at it. A failed default restore on the safe path
    // keeps the capture for retry; on the unsafe-enumeration path the
    // disabled TIP plus removed override already return the user to a
    // remaining installed item, and restored=0 in the evidence says
    // plainly that no configuration restore happened.
    result = (disabled != FALSE && overrideRestored && (restored != FALSE || !listReplacementSafe))
                 ? ERROR_SUCCESS
                 : ERROR_FUNCTION_FAILED;
    if (result == ERROR_SUCCESS) {
      ClearCapturedPreviousDefaultInputMethod();
    }
  } else {
    // Evidence on every exit path: an absent RestoreDefaultEvidence
    // after a failed restore (CI 51693205779) hid which step failed.
    const std::wstring evidence = L"disabled=0 restored=0 overrideRestored=0 captured=" +
                                  std::to_wstring(captured.size()) + L" listSafe=" +
                                  std::to_wstring(listReplacementSafe ? 1 : 0) + L" procMissing=1";
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"RestoreDefaultEvidence", REG_SZ,
                    evidence.c_str(), static_cast<DWORD>((evidence.size() + 1) * sizeof(wchar_t)));
  }
  FreeLibrary(inputDll);
  return result;
}

// ---------------------------------------------------------------------
// Per-user uninstall modes. The uninstaller is elevated; under
// over-the-shoulder UAC its HKCU/AppData belong to the admin account
// that approved the prompt, not to the user who owns the Suborno
// settings. The installer therefore runs these modes through
// ExecAsOriginalUser so HKCU and the known folders resolve in the
// original user's context, exactly like --restore-default-input.
// Every mode verifies its result by readback and returns non-zero on
// any unproven step; an API success alone is not acceptance.
// ---------------------------------------------------------------------

struct RegistryDwordValue {
  enum class Status { Found, Absent, Error };
  Status status = Status::Error;
  DWORD value = 0;
};

RegistryDwordValue ReadRegistryDwordValue(const wchar_t *subKey, const wchar_t *valueName) {
  RegistryDwordValue result;
  HKEY key = nullptr;
  const LONG openStatus = RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &key);
  if (openStatus == ERROR_FILE_NOT_FOUND) {
    result.status = RegistryDwordValue::Status::Absent;
    return result;
  }
  if (openStatus != ERROR_SUCCESS) {
    return result;
  }
  DWORD type = 0;
  DWORD value = 0;
  DWORD bytes = sizeof(value);
  const LONG readStatus =
      RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<BYTE *>(&value), &bytes);
  RegCloseKey(key);
  if (readStatus == ERROR_FILE_NOT_FOUND) {
    result.status = RegistryDwordValue::Status::Absent;
  } else if (readStatus == ERROR_SUCCESS && type == REG_DWORD && bytes == sizeof(value)) {
    result.status = RegistryDwordValue::Status::Found;
    result.value = value;
  }
  return result;
}

// --remove-autostart: delete the HKCU Run entry only while it still
// points at this installation's host ("<app>\Suborno.exe" --tray, the
// exact command the host writes). A value pointing elsewhere is the
// user's or another installation's and is preserved.
DWORD RemoveAutoStartEntry(const std::filesystem::path &installDirectory) {
  constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
  const RegistryStringValue existing = ReadRegistryStringValue(kRunKey, L"SubornoIME");
  if (existing.status == RegistryStringValue::Status::Absent) {
    std::wcout << L"No per-user Suborno auto-start Run entry exists.\n";
    return ERROR_SUCCESS;
  }
  if (existing.status != RegistryStringValue::Status::Found) {
    std::wcerr << L"Could not read the per-user Suborno auto-start Run entry.\n";
    return ERROR_FUNCTION_FAILED;
  }
  const std::wstring expected = L"\"" + (installDirectory / L"Suborno.exe").native() + L"\" --tray";
  if (_wcsicmp(existing.value.c_str(), expected.c_str()) != 0) {
    std::wcout << L"Preserving SubornoIME Run value because it does not match the "
                  L"uninstall path: "
               << existing.value << L"\n";
    return ERROR_SUCCESS;
  }
  const LONG deleteStatus = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, L"SubornoIME");
  const RegistryStringValue after = ReadRegistryStringValue(kRunKey, L"SubornoIME");
  if ((deleteStatus != ERROR_SUCCESS && deleteStatus != ERROR_FILE_NOT_FOUND) ||
      after.status != RegistryStringValue::Status::Absent) {
    std::wcerr << L"Could not remove the per-user Suborno auto-start Run entry.\n";
    return ERROR_FUNCTION_FAILED;
  }
  std::wcout << L"Removed per-user Suborno auto-start Run entry (readback verified).\n";
  return ERROR_SUCCESS;
}

// .sbd file association, decided only in the original user's context.
// The elevated installer must never read the per-user UserChoice from
// its own HKCU: under over-the-shoulder UAC that is the admin
// account's choice, so claiming (or preserving) based on it could
// override the real user's foreign association. These modes run via
// ExecAsOriginalUser; the installer only registers the ProgId and the
// Open-with choice machine-wide and never claims the .sbd default.
constexpr wchar_t kSbdProgId[] = L"Suborno.BinaryDictionary";
constexpr wchar_t kSbdUserChoiceKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\.sbd\\UserChoice";
constexpr wchar_t kSbdPerUserClassesKey[] = L"Software\\Classes\\.sbd";
constexpr wchar_t kSbdMachineClassesKey[] = L"Software\\Classes\\.sbd";

struct SbdProgIdValue {
  enum class Status { Found, Absent, Error };
  Status status = Status::Error;
  std::wstring value;
};

SbdProgIdValue ReadSbdProgId(HKEY root, const wchar_t *subKey, const wchar_t *valueName) {
  SbdProgIdValue result;
  std::array<wchar_t, 512> buffer{};
  DWORD bytes = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
  DWORD flags = RRF_RT_REG_SZ;
  if (root == HKEY_LOCAL_MACHINE) {
    flags |= RRF_SUBKEY_WOW6464KEY;
  }
  const LONG status = RegGetValueW(root, subKey, valueName, flags, nullptr, buffer.data(), &bytes);
  if (status == ERROR_FILE_NOT_FOUND) {
    result.status = SbdProgIdValue::Status::Absent;
    return result;
  }
  if (status != ERROR_SUCCESS) {
    return result; // Unreadable or non-string: fail closed, touch nothing.
  }
  const size_t chars = bytes / sizeof(wchar_t);
  const wchar_t *const begin = buffer.data();
  const wchar_t *const end = begin + (chars < buffer.size() ? chars : buffer.size());
  const wchar_t *const terminator = std::find(begin, end, L'\0');
  result.value.assign(begin, terminator);
  result.status = SbdProgIdValue::Status::Found;
  return result;
}

bool IsForeignSbdProgId(const SbdProgIdValue &progId) {
  return progId.status == SbdProgIdValue::Status::Found && !progId.value.empty() &&
         _wcsicmp(progId.value.c_str(), kSbdProgId) != 0;
}

void NotifySbdAssociationChanged() {
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

// --claim-sbd-association-if-unclaimed: claim the per-user .sbd
// default (HKCU\Software\Classes\.sbd) only when nothing else owns
// it for this user: a foreign UserChoice, a foreign per-user Classes
// default, or a foreign machine Classes default all preserve the
// existing association and Suborno stays an Open-with choice. An
// unreadable value fails closed with no write.
DWORD ClaimSbdAssociationIfUnclaimed() {
  const SbdProgIdValue userChoice = ReadSbdProgId(HKEY_CURRENT_USER, kSbdUserChoiceKey, L"ProgId");
  const SbdProgIdValue perUser = ReadSbdProgId(HKEY_CURRENT_USER, kSbdPerUserClassesKey, L"");
  const SbdProgIdValue machine = ReadSbdProgId(HKEY_LOCAL_MACHINE, kSbdMachineClassesKey, L"");
  if (userChoice.status == SbdProgIdValue::Status::Error ||
      perUser.status == SbdProgIdValue::Status::Error ||
      machine.status == SbdProgIdValue::Status::Error) {
    std::wcerr << L"Could not read the current .sbd association; leaving it untouched.\n";
    return ERROR_FUNCTION_FAILED;
  }
  if (IsForeignSbdProgId(userChoice) || IsForeignSbdProgId(perUser) ||
      IsForeignSbdProgId(machine)) {
    std::wcout << L".sbd already belongs to another program for this user; "
                  L"keeping it, Suborno is only an Open-with choice.\n";
    return ERROR_SUCCESS;
  }
  if (RegSetKeyValueW(HKEY_CURRENT_USER, kSbdPerUserClassesKey, L"", REG_SZ, kSbdProgId,
                      static_cast<DWORD>((wcslen(kSbdProgId) + 1) * sizeof(wchar_t))) !=
      ERROR_SUCCESS) {
    std::wcerr << L"Could not claim the per-user .sbd association.\n";
    return ERROR_FUNCTION_FAILED;
  }
  const SbdProgIdValue after = ReadSbdProgId(HKEY_CURRENT_USER, kSbdPerUserClassesKey, L"");
  if (after.status != SbdProgIdValue::Status::Found ||
      _wcsicmp(after.value.c_str(), kSbdProgId) != 0) {
    std::wcerr << L"Per-user .sbd association claim could not be verified by readback.\n";
    return ERROR_FUNCTION_FAILED;
  }
  NotifySbdAssociationChanged();
  std::wcout << L"Claimed the per-user .sbd association (readback verified).\n";
  return ERROR_SUCCESS;
}

// --remove-sbd-association-if-ours: remove the per-user .sbd default
// only while it still points at our ProgId. A foreign per-user
// default survives uninstall untouched, and the UserChoice key is
// never touched (Windows owns its hash; deleting it is not a
// supported association change).
DWORD RemoveSbdAssociationIfOurs() {
  const SbdProgIdValue perUser = ReadSbdProgId(HKEY_CURRENT_USER, kSbdPerUserClassesKey, L"");
  if (perUser.status == SbdProgIdValue::Status::Error) {
    std::wcerr << L"Could not read the per-user .sbd association; leaving it untouched.\n";
    return ERROR_FUNCTION_FAILED;
  }
  if (perUser.status == SbdProgIdValue::Status::Absent || perUser.value.empty() ||
      IsForeignSbdProgId(perUser)) {
    std::wcout << L"Per-user .sbd default is not Suborno's; leaving it untouched.\n";
    return ERROR_SUCCESS;
  }
  const LONG deleteStatus = RegDeleteKeyValueW(HKEY_CURRENT_USER, kSbdPerUserClassesKey, L"");
  const SbdProgIdValue after = ReadSbdProgId(HKEY_CURRENT_USER, kSbdPerUserClassesKey, L"");
  if ((deleteStatus != ERROR_SUCCESS && deleteStatus != ERROR_FILE_NOT_FOUND) ||
      after.status == SbdProgIdValue::Status::Error ||
      (after.status == SbdProgIdValue::Status::Found && !after.value.empty())) {
    std::wcerr << L"Could not remove the per-user .sbd association.\n";
    return ERROR_FUNCTION_FAILED;
  }
  NotifySbdAssociationChanged();
  std::wcout << L"Removed the per-user .sbd association (it was Suborno's).\n";
  return ERROR_SUCCESS;
}

// --restore-indicator: undo the hidden language indicator using the
// state SettingsStore saved under HKCU\Software\Suborno before hiding
// (PreviousLangBarShowStatus / PreviousLangBarShowStatusExisted /
// PreviousLegacyLanguageBarEnabled). Mirrors the Settings show path:
// legacy desktop bar via SPI_SETSYSTEMLANGUAGEBAR (pvParam is the BOOL
// by value, not a pointer), ShowStatus written back or deleted when it
// did not exist before, readback-verified, and the saved values are
// dropped only after a proven restore so a retry (or a reinstall)
// never overwrites the original pre-Suborno state with the hidden one.
DWORD RestoreLanguageIndicator() {
  constexpr DWORD kSpiSetSystemLanguageBar = 0x1051;
  constexpr wchar_t kSubornoKey[] = L"Software\\Suborno";
  constexpr wchar_t kLangBarKey[] = L"Software\\Microsoft\\CTF\\LangBar";

  const RegistryDwordValue existed =
      ReadRegistryDwordValue(kSubornoKey, L"PreviousLangBarShowStatusExisted");
  if (existed.status == RegistryDwordValue::Status::Absent) {
    // No saved previous state: Windows itself is left exactly as it
    // is, but the persisted hide choices must still be cleared so a
    // reinstall (settings are kept by policy) cannot re-apply the
    // standard or experimental hide from a stale opt-in.
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSubornoKey, 0, KEY_WRITE, &key) == ERROR_SUCCESS) {
      const DWORD showIndicator = 0;
      RegSetValueExW(key, L"HideLanguageIndicator", 0, REG_DWORD,
                     reinterpret_cast<const BYTE *>(&showIndicator), sizeof(showIndicator));
      RegSetValueExW(key, L"HideTaskbarIndicatorExperimental", 0, REG_DWORD,
                     reinterpret_cast<const BYTE *>(&showIndicator), sizeof(showIndicator));
      RegCloseKey(key);
    }
    // Nothing was captured (never opted in, or the applied state was
    // already live when the marker was lost): leave Windows exactly
    // as it is, but still clear the opt-in so a reinstall does not
    // re-hide without fresh consent.
    const DWORD showIndicator = 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, kSubornoKey, L"HideLanguageIndicatorOptIn", REG_DWORD,
                    &showIndicator, sizeof(showIndicator));
    RegSetKeyValueW(HKEY_CURRENT_USER, kSubornoKey, L"HideLanguageIndicator", REG_DWORD,
                    &showIndicator, sizeof(showIndicator));
    std::wcout << L"No saved Windows language bar state; nothing to restore.\n";
    return ERROR_SUCCESS;
  }
  if (existed.status != RegistryDwordValue::Status::Found) {
    std::wcerr << L"Saved Windows language bar state is unreadable; keeping it for retry.\n";
    return ERROR_FUNCTION_FAILED;
  }
  const RegistryDwordValue previousLegacy =
      ReadRegistryDwordValue(kSubornoKey, L"PreviousLegacyLanguageBarEnabled");
  if (previousLegacy.status == RegistryDwordValue::Status::Error) {
    std::wcerr << L"Saved legacy language bar state is unreadable; keeping it for retry.\n";
    return ERROR_FUNCTION_FAILED;
  }
  RegistryDwordValue previousShowStatus;
  if (existed.value != 0) {
    previousShowStatus = ReadRegistryDwordValue(kSubornoKey, L"PreviousLangBarShowStatus");
    if (previousShowStatus.status != RegistryDwordValue::Status::Found) {
      std::wcerr << L"Saved language bar ShowStatus is unreadable; keeping it for retry.\n";
      return ERROR_FUNCTION_FAILED;
    }
  }

  bool success = true;
  if (existed.value != 0) {
    success = success && RegSetKeyValueW(HKEY_CURRENT_USER, kLangBarKey, L"ShowStatus", REG_DWORD,
                                         &previousShowStatus.value,
                                         sizeof(previousShowStatus.value)) == ERROR_SUCCESS;
    const RegistryDwordValue after = ReadRegistryDwordValue(kLangBarKey, L"ShowStatus");
    success = success && after.status == RegistryDwordValue::Status::Found &&
              after.value == previousShowStatus.value;
    // No ShowFloating notify here: the seeded-state leg proved
    // registry ShowStatus + SPI alone hold the restored surface,
    // while the notify path flipped the final state back to
    // ShowStatus=3/SPI=False after the helper reported success
    // (CI runs 51672191838/51672827245/51673496725).
  } else {
    const LONG deleteStatus = RegDeleteKeyValueW(HKEY_CURRENT_USER, kLangBarKey, L"ShowStatus");
    const RegistryDwordValue after = ReadRegistryDwordValue(kLangBarKey, L"ShowStatus");
    success = success && (deleteStatus == ERROR_SUCCESS || deleteStatus == ERROR_FILE_NOT_FOUND) &&
              after.status == RegistryDwordValue::Status::Absent;
  }
  if (previousLegacy.status == RegistryDwordValue::Status::Found) {
    const BOOL legacyEnabled = previousLegacy.value != 0 ? TRUE : FALSE;
    if (SystemParametersInfoW(kSpiSetSystemLanguageBar, 0,
                              reinterpret_cast<PVOID>(static_cast<ULONG_PTR>(legacyEnabled)),
                              SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) == FALSE) {
      success = false;
    } else {
      BOOL legacyAfter = FALSE;
      if (SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, &legacyAfter, 0) == FALSE ||
          (legacyAfter != FALSE) != (legacyEnabled != FALSE)) {
        success = false;
      }
    }
  }
  // Convergence: the lang-bar notify / SPI broadcast can be applied
  // asynchronously by the shell and flip the state back after the
  // immediate readback above passed (CI run 51672191838: helper
  // reported restored, final state ShowStatus=3/SPI=False). Re-assert
  // and re-read both surfaces until they hold the saved state, bounded.
  int heldChecks = 0;
  for (int attempt = 0; success && attempt < 60; ++attempt) {
    const RegistryDwordValue showAfter = ReadRegistryDwordValue(kLangBarKey, L"ShowStatus");
    const bool showOk = existed.value != 0
                            ? (showAfter.status == RegistryDwordValue::Status::Found &&
                               showAfter.value == previousShowStatus.value)
                            : showAfter.status == RegistryDwordValue::Status::Absent;
    bool legacyOk = true;
    if (previousLegacy.status == RegistryDwordValue::Status::Found) {
      BOOL legacyAfter = FALSE;
      legacyOk = SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, &legacyAfter, 0) != FALSE &&
                 (legacyAfter != FALSE) == (previousLegacy.value != 0);
    }
    if (showOk && legacyOk) {
      // Dwell: an async flipper re-hid the indicator within 2 s of
      // helper exit in CI 51672191838..51674672967 even with no
      // notify. Require the restored state to hold ~2 s,
      // re-asserting after any flip, before dropping saved state.
      if (++heldChecks >= 20) {
        break;
      }
      Sleep(100);
      continue;
    }
    heldChecks = 0;
    if (attempt == 59) {
      success = false;
      break;
    }
    if (!showOk && existed.value != 0) {
      RegSetKeyValueW(HKEY_CURRENT_USER, kLangBarKey, L"ShowStatus", REG_DWORD,
                      &previousShowStatus.value, sizeof(previousShowStatus.value));
    }
    if (!legacyOk) {
      const BOOL legacyEnabled = previousLegacy.value != 0 ? TRUE : FALSE;
      SystemParametersInfoW(kSpiSetSystemLanguageBar, 0,
                            reinterpret_cast<PVOID>(static_cast<ULONG_PTR>(legacyEnabled)),
                            SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    }
    Sleep(100);
  }
  if (!success) {
    std::wcerr << L"Could not fully restore the Windows language indicator state; "
                  L"the saved previous values were kept.\n";
    return ERROR_FUNCTION_FAILED;
  }

  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kSubornoKey, 0, KEY_WRITE, &key) == ERROR_SUCCESS) {
    RegDeleteValueW(key, L"PreviousLangBarShowStatus");
    RegDeleteValueW(key, L"PreviousLegacyLanguageBarEnabled");
    RegDeleteValueW(key, L"PreviousLangBarShowStatusExisted");
    // Explicit opt-out, not delete: HideLanguageIndicatorOptIn is
    // the persisted consent choice (default off). Writing 0 makes
    // every later settings save apply the restored shown state and
    // a reinstall preserves the opt-out instead of re-hiding. The
    // pre-decision HideLanguageIndicator name is zeroed too so no
    // stale hidden-by-default value can be misread as consent.
    const DWORD showIndicator = 0;
    RegSetValueExW(key, L"HideLanguageIndicatorOptIn", 0, REG_DWORD,
                   reinterpret_cast<const BYTE *>(&showIndicator), sizeof(showIndicator));
    RegSetValueExW(key, L"HideLanguageIndicator", 0, REG_DWORD,
                   reinterpret_cast<const BYTE *>(&showIndicator), sizeof(showIndicator));
    // The experimental taskbar-hide opt-in must not survive uninstall
    // either: a reinstall starts from the restored Windows state, not
    // from legacy-bar-ON + Hidden.
    RegSetValueExW(key, L"HideTaskbarIndicatorExperimental", 0, REG_DWORD,
                   reinterpret_cast<const BYTE *>(&showIndicator), sizeof(showIndicator));
    RegCloseKey(key);
  }
  const RegistryDwordValue marker =
      ReadRegistryDwordValue(kSubornoKey, L"PreviousLangBarShowStatusExisted");
  if (marker.status != RegistryDwordValue::Status::Absent) {
    std::wcerr << L"Language indicator restored but the saved-state marker remains.\n";
    return ERROR_FUNCTION_FAILED;
  }
  std::wcout << L"Restored the Windows language indicator state saved before Suborno hid it "
                L"(readback verified).\n";
  return ERROR_SUCCESS;
}

// Recursive delete that never follows a reparse point: a junction or
// symlink inside (or as) the Suborno data folder is removed as a link
// only, so delete-all can never escape into a target outside the
// user's Suborno folder. Read-only files are made writable first.
// Returns true only when the path is verified gone afterwards.
bool DeleteTreeNoFollow(const std::filesystem::path &path) {
  const DWORD attributes = GetFileAttributesW(path.c_str());
  if (attributes == INVALID_FILE_ATTRIBUTES) {
    return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
  }
  if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
      (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
    if ((attributes & FILE_ATTRIBUTE_READONLY) != 0) {
      SetFileAttributesW(path.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
    }
    const bool removed = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0
                             ? RemoveDirectoryW(path.c_str()) != FALSE
                             : DeleteFileW(path.c_str()) != FALSE;
    return removed && GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
  }
  bool success = true;
  std::error_code error;
  std::filesystem::directory_iterator iterator(path, error);
  if (error) {
    return false;
  }
  const std::filesystem::directory_iterator end;
  while (iterator != end) {
    const std::filesystem::path child = iterator->path();
    iterator.increment(error);
    if (error) {
      return false;
    }
    if (!DeleteTreeNoFollow(child)) {
      success = false;
    }
  }
  if ((attributes & FILE_ATTRIBUTE_READONLY) != 0) {
    SetFileAttributesW(path.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
  }
  success = RemoveDirectoryW(path.c_str()) != FALSE && success;
  return success && GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
}

// One AppData\Suborno folder, resolved from the original user's own
// known folder (this mode runs via ExecAsOriginalUser). The target is
// accepted only when the canonical base is a real directory, the
// target is exactly <base>\Suborno, and neither path is a root; a
// redirected or tampered known folder can therefore not turn
// delete-all into a recursive delete of some other tree.
bool DeleteSubornoDataFolder(REFKNOWNFOLDERID folderId, const wchar_t *label) {
  PWSTR rawPath = nullptr;
  const HRESULT hr = SHGetKnownFolderPath(folderId, KF_FLAG_DEFAULT, nullptr, &rawPath);
  if (FAILED(hr) || rawPath == nullptr) {
    std::wcerr << L"Could not resolve the per-user " << label << L" folder.\n";
    return false;
  }
  const std::filesystem::path base(rawPath);
  CoTaskMemFree(rawPath);
  std::error_code error;
  const std::filesystem::path canonicalBase = std::filesystem::canonical(base, error);
  if (error || !canonicalBase.is_absolute() || canonicalBase == canonicalBase.root_path() ||
      canonicalBase.filename().empty()) {
    std::wcerr << L"Refusing delete-all for an unsafe " << label << L" path: " << base.native()
               << L"\n";
    return false;
  }
  const std::filesystem::path target = canonicalBase / L"Suborno";
  if (target.parent_path() != canonicalBase || target.filename() != L"Suborno") {
    std::wcerr << L"Refusing delete-all for an unexpected target path: " << target.native()
               << L"\n";
    return false;
  }
  if (!DeleteTreeNoFollow(target)) {
    std::wcerr << L"Could not delete the per-user Suborno data folder: " << target.native()
               << L"\n";
    return false;
  }
  std::wcout << L"Deleted per-user Suborno data folder (verified absent): " << target.native()
             << L"\n";
  return true;
}

// --delete-user-data: the explicit delete-all opt-in only. Default
// uninstall never calls this mode, so settings and learned words stay
// for reinstall. Removes HKCU\Software\Suborno and the Roaming/Local
// AppData Suborno folders of the original user, each verified absent.
DWORD DeleteUserData() {
  bool success = DeleteSubornoDataFolder(FOLDERID_RoamingAppData, L"Roaming AppData");
  success = DeleteSubornoDataFolder(FOLDERID_LocalAppData, L"Local AppData") && success;
  const LONG deleteStatus = RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Suborno");
  HKEY key = nullptr;
  const LONG openStatus = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, KEY_READ, &key);
  if (openStatus == ERROR_SUCCESS) {
    RegCloseKey(key);
  }
  const bool registryGone =
      (deleteStatus == ERROR_SUCCESS || deleteStatus == ERROR_FILE_NOT_FOUND) &&
      openStatus == ERROR_FILE_NOT_FOUND;
  if (!registryGone) {
    std::wcerr << L"Could not delete HKCU\\Software\\Suborno (delete-all-data opt-in).\n";
    success = false;
  } else {
    std::wcout << L"Deleted HKCU\\Software\\Suborno (delete-all-data opt-in, verified absent).\n";
  }
  return success ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
}

} // namespace

int wmain(int argc, wchar_t *argv[]) {
  if (argc < 2 || argv[1] == nullptr || argv[1][0] == L'\0') {
    std::wcerr << L"Usage: SubornoTsfCleanup.exe <install-directory> "
                  L"[--silent|--graceful-only|--delete-dlls|"
                  L"--rename-dlls-for-uninstall|--rename-for-upgrade|"
                  L"--restore-default-input|"
                  L"--remove-autostart|--restore-indicator|--delete-user-data|"
                  L"--claim-sbd-association-if-unclaimed|"
                  L"--remove-sbd-association-if-ours]\n";
    return ERROR_INVALID_PARAMETER;
  }

  const std::filesystem::path installDirectory(argv[1]);
  const bool deleteDlls = argc >= 3 && _wcsicmp(argv[2], L"--delete-dlls") == 0;
  const bool renameDllsForUninstall =
      argc >= 3 && _wcsicmp(argv[2], L"--rename-dlls-for-uninstall") == 0;
  const bool renameForUpgrade = argc >= 3 && _wcsicmp(argv[2], L"--rename-for-upgrade") == 0;
  const bool silent = argc >= 3 && _wcsicmp(argv[2], L"--silent") == 0;
  const bool gracefulOnly = argc >= 3 && _wcsicmp(argv[2], L"--graceful-only") == 0;
  const bool restoreDefaultInput = argc >= 3 && _wcsicmp(argv[2], L"--restore-default-input") == 0;
  const bool removeAutoStart = argc >= 3 && _wcsicmp(argv[2], L"--remove-autostart") == 0;
  const bool restoreIndicator = argc >= 3 && _wcsicmp(argv[2], L"--restore-indicator") == 0;
  const bool deleteUserData = argc >= 3 && _wcsicmp(argv[2], L"--delete-user-data") == 0;
  const bool claimSbdAssociation =
      argc >= 3 && _wcsicmp(argv[2], L"--claim-sbd-association-if-unclaimed") == 0;
  const bool removeSbdAssociation =
      argc >= 3 && _wcsicmp(argv[2], L"--remove-sbd-association-if-ours") == 0;
  if (argc > 3 ||
      (argc >= 3 && !deleteDlls && !renameDllsForUninstall && !renameForUpgrade && !silent &&
       !gracefulOnly && !restoreDefaultInput && !removeAutoStart && !restoreIndicator &&
       !deleteUserData && !claimSbdAssociation && !removeSbdAssociation) ||
      (silent && gracefulOnly)) {
    return ERROR_INVALID_PARAMETER;
  }
  try {
    if (deleteDlls) {
      return static_cast<int>(DeleteSubornoTsfDlls(installDirectory));
    }
    if (restoreDefaultInput) {
      return static_cast<int>(RestoreDefaultInputMethod());
    }
    if (renameDllsForUninstall) {
      return static_cast<int>(RenameInstalledBinaries(installDirectory, false));
    }
    if (renameForUpgrade) {
      return static_cast<int>(RenameInstalledBinaries(installDirectory, true));
    }
    if (removeAutoStart) {
      return static_cast<int>(RemoveAutoStartEntry(installDirectory));
    }
    if (restoreIndicator) {
      return static_cast<int>(RestoreLanguageIndicator());
    }
    if (deleteUserData) {
      return static_cast<int>(DeleteUserData());
    }
    if (claimSbdAssociation) {
      return static_cast<int>(ClaimSbdAssociationIfUnclaimed());
    }
    if (removeSbdAssociation) {
      return static_cast<int>(RemoveSbdAssociationIfOurs());
    }
    return CloseTsfDllUsers(installDirectory, silent, gracefulOnly);
  } catch (const std::filesystem::filesystem_error &exception) {
    std::wcerr << L"Filesystem error while locating Suborno TSF DLLs: " << exception.what()
               << L"\n";
    return ERROR_PATH_NOT_FOUND;
  } catch (...) {
    std::wcerr << L"Unexpected failure while closing Suborno TSF DLL users.\n";
    return ERROR_UNHANDLED_EXCEPTION;
  }
}
