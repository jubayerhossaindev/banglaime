// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// Native Restart Manager helper used for in-place Suborno upgrades/replacements.
// It fails closed when an active process still maps a Suborno TSF DLL. During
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
           _wcsnicmp(filename.c_str(), L"SubornoTSF", 10) == 0) &&
          filename.find(L".dll.delete-") != std::wstring::npos) {
        if (DeleteFileW(entry.path().c_str())) {
          std::wcout << L"Removed renamed TSF DLL leftover: " << entry.path().native() << L"\n";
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

// Uninstall path (BUG-020/028): the TSF server is already unregistered, so no
// new process can map these DLLs. A mapped DLL cannot be deleted but can be
// renamed on the same volume. Moving it out of the install directory (to
// %TEMP%, or beside the install directory when %TEMP% is on another volume)
// leaves the install directory empty; renaming in place is the last
// fallback. After the move the original name is free immediately, which is
// what makes reinstall without a restart safe.
DWORD RenameDllsForUninstall(const std::filesystem::path &directory) {
  std::vector<std::wstring> filePaths;
  DWORD status = FindSubornoTsfDlls(directory, filePaths);
  if (status != ERROR_SUCCESS) {
    return status;
  }

  SweepRenamedLeftovers(directory);
  SweepRenamedLeftovers(TempDirectory());
  SweepRenamedLeftovers(directory.parent_path());

  bool queuedInPlaceForRestart = false;
  unsigned int counter = 0;
  for (const std::wstring &filePath : filePaths) {
    const std::filesystem::path original(filePath);
    // Candidate destinations, best first: %TEMP% keeps the leftover out of
    // sight, the install directory's parent is guaranteed to be on the same
    // volume (a mapped image can only be renamed within one volume), and
    // renaming in place always works as the last resort.
    std::vector<std::filesystem::path> destinations;
    const std::filesystem::path tempDirectory = TempDirectory();
    if (!tempDirectory.empty()) {
      destinations.push_back(tempDirectory);
    }
    if (!directory.parent_path().empty()) {
      destinations.push_back(directory.parent_path());
    }
    destinations.push_back(directory);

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
      std::wcerr << L"Could not rename TSF DLL for uninstall: " << filePath << L" (" << renameError
                 << L")\n";
      return renameError == ERROR_SUCCESS ? ERROR_ACCESS_DENIED : renameError;
    }
    std::wcout << L"Renamed unregistered TSF DLL for removal: " << filePath << L" -> "
               << renamed.native() << L"\n";

    // The DLL was just unregistered and the application host has quit, so a
    // mapping process often releases its handle within moments. Retry
    // briefly before queueing: when the handle frees up, the renamed file
    // is deleted now and no leftover (or pending entry) remains at all.
    bool removedImmediately = false;
    for (unsigned int attempt = 0; attempt < 20 && !removedImmediately; ++attempt) {
      removedImmediately = DeleteFileW(renamed.c_str()) != FALSE;
      if (!removedImmediately) {
        Sleep(100);
      }
    }
    if (removedImmediately) {
      std::wcout << L"Removed TSF DLL immediately: " << renamed.native() << L"\n";
      continue;
    }
    // Still mapped by a running process: queue only the unique name. The
    // original name stays free, so a same-version reinstall before restart
    // writes a new DLL that no pending entry can ever target.
    if (!MoveFileExW(renamed.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
      const DWORD error = GetLastError();
      std::wcerr << L"Could not queue renamed TSF DLL for restart deletion: " << renamed.native()
                 << L" (" << error << L")\n";
      // Restore the original name so the uninstaller can fail closed and be
      // retried instead of leaving an untracked orphan.
      if (!MoveFileExW(renamed.c_str(), original.c_str(), 0)) {
        std::wcerr << L"Could not restore TSF DLL name after queue failure: " << filePath << L"\n";
      }
      return error == ERROR_SUCCESS ? ERROR_ACCESS_DENIED : error;
    }
    if (renamed.parent_path() == directory) {
      queuedInPlaceForRestart = true;
    }
    std::wcout << L"Queued renamed TSF DLL for deletion at next restart: " << renamed.native()
               << L"\n";
  }

  if (queuedInPlaceForRestart) {
    // Queue the install directory itself after the renamed files (pending
    // operations run in order at boot). If Suborno is reinstalled into the
    // same directory before the restart, the directory is non-empty and
    // Windows simply leaves it in place.
    if (MoveFileExW(directory.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
      std::wcout << L"Queued install directory for removal at next restart if empty: "
                 << directory.native() << L"\n";
    } else {
      std::wcerr << L"Could not queue install directory for restart removal: " << directory.native()
                 << L" (" << GetLastError() << L")\n";
    }
  }

  // Verify the contract: no DLL remains under an original (reinstallable)
  // name. Renamed leftovers are tracked by their unique pending entries.
  std::vector<std::wstring> remainingFiles;
  status = FindSubornoTsfDlls(directory, remainingFiles);
  if (status != ERROR_SUCCESS) {
    return status;
  }
  if (!remainingFiles.empty()) {
    std::wcerr << L"Suborno TSF DLLs remain under original names after rename.\n";
    return ERROR_BUSY;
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
std::wstring CapturedPreviousDefaultInputMethod() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Suborno", 0, KEY_READ | KEY_WRITE, &key) !=
      ERROR_SUCCESS) {
    return {};
  }
  std::array<wchar_t, 192> item{};
  DWORD type = 0;
  DWORD bytes = static_cast<DWORD>(item.size() * sizeof(wchar_t));
  const LONG status = RegQueryValueExW(key, L"PreviousDefaultInputMethod", nullptr, &type,
                                       reinterpret_cast<BYTE *>(item.data()), &bytes);
  RegCloseKey(key);
  if (status != ERROR_SUCCESS || type != REG_SZ || bytes <= sizeof(wchar_t)) {
    return {};
  }
  item.back() = L'\0';
  std::wstring value(item.data());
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
  if (installLayoutOrTip != nullptr && setDefaultLayoutOrTip != nullptr) {
    const std::vector<std::wstring> captured = CapturedPreviousInputConfiguration();
    const std::wstring previous = CapturedPreviousDefaultInputMethod();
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
    BOOL restored = FALSE;
    if (!previous.empty()) {
      // Complete intended configuration in one call, then pinpoint the
      // captured default. An API TRUE alone is not acceptance, but the
      // uninstaller has no TSF thread context for GetActiveProfile; the
      // next sign-in/app start is the runtime verification.
      const std::wstring classicList = joinItems(captured, previous);
      restored = installLayoutOrTip(classicList.c_str(), 0) != FALSE &&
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
      restored = installLayoutOrTip(classicList.c_str(), 0) != FALSE &&
                         setDefaultLayoutOrTip(kUsLayout, 0) != FALSE
                     ? TRUE
                     : FALSE;
    }
    {
      // Restore captured default-input-method override only if it still
      // points at Suborno (a later deliberate user choice is preserved).
      std::array<wchar_t, 192> current{};
      DWORD bytes = static_cast<DWORD>(current.size() * sizeof(wchar_t));
      const bool isSubornoOverride =
          RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile",
                       L"InputMethodOverride", RRF_RT_REG_SZ, nullptr, current.data(),
                       &bytes) == ERROR_SUCCESS &&
          _wcsicmp(current.data(), L"0845:{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
                                   L"{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}") == 0;
      if (isSubornoOverride) {
        std::array<wchar_t, 192> previousOverride{};
        DWORD prevBytes = static_cast<DWORD>(previousOverride.size() * sizeof(wchar_t));
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno",
                         L"PreviousDefaultInputMethodOverride", RRF_RT_REG_SZ, nullptr,
                         previousOverride.data(), &prevBytes) == ERROR_SUCCESS &&
            previousOverride[0] != L'\0') {
          RegSetKeyValueW(
              HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile",
              L"InputMethodOverride", REG_SZ, previousOverride.data(),
              static_cast<DWORD>((wcslen(previousOverride.data()) + 1) * sizeof(wchar_t)));
        } else {
          HKEY profileKey = nullptr;
          if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", 0,
                            KEY_WRITE, &profileKey) == ERROR_SUCCESS) {
            RegDeleteValueW(profileKey, L"InputMethodOverride");
            RegCloseKey(profileKey);
          }
        }
      }
    }
    const BOOL disabled = installLayoutOrTip(kSubornoTip, kIlotUninstall);
    // Also disable any stale 0x0409 item from older builds.
    installLayoutOrTip(kStaleSubornoTip, kIlotUninstall);
    result = (disabled != FALSE && restored != FALSE) ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
    if (result == ERROR_SUCCESS) {
      ClearCapturedPreviousDefaultInputMethod();
    }
  }
  FreeLibrary(inputDll);
  return result;
}

} // namespace

int wmain(int argc, wchar_t *argv[]) {
  if (argc < 2 || argv[1] == nullptr || argv[1][0] == L'\0') {
    std::wcerr << L"Usage: SubornoTsfCleanup.exe <install-directory> "
                  L"[--silent|--graceful-only|--delete-dlls|"
                  L"--rename-dlls-for-uninstall|--restore-default-input]\n";
    return ERROR_INVALID_PARAMETER;
  }

  const std::filesystem::path installDirectory(argv[1]);
  const bool deleteDlls = argc >= 3 && _wcsicmp(argv[2], L"--delete-dlls") == 0;
  const bool renameDllsForUninstall =
      argc >= 3 && _wcsicmp(argv[2], L"--rename-dlls-for-uninstall") == 0;
  const bool silent = argc >= 3 && _wcsicmp(argv[2], L"--silent") == 0;
  const bool gracefulOnly = argc >= 3 && _wcsicmp(argv[2], L"--graceful-only") == 0;
  const bool restoreDefaultInput = argc >= 3 && _wcsicmp(argv[2], L"--restore-default-input") == 0;
  if (argc > 3 ||
      (argc >= 3 && !deleteDlls && !renameDllsForUninstall && !silent && !gracefulOnly &&
       !restoreDefaultInput) ||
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
      return static_cast<int>(RenameDllsForUninstall(installDirectory));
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
