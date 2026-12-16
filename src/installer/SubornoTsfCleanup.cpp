// SPDX-License-Identifier: GPL-3.0-or-later
// Native Restart Manager helper used for in-place Suborno upgrades/replacements.
// It fails closed when an active process still maps a Suborno TSF DLL; the
// uninstaller uses Inno Setup's uninsrestartdelete policy after unregistering TSF.

// The Restart Manager SDK header depends on declarations from windows.h.
// Keep this Windows SDK include order stable across clang-format runs.
// clang-format off
#include <windows.h>
#include <restartmanager.h>
// clang-format on

#include <algorithm>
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
      if (filename.size() >= 13 && _wcsnicmp(filename.c_str(), L"SubornoTSF", 10) == 0 &&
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

} // namespace

int wmain(int argc, wchar_t *argv[]) {
  if (argc < 2 || argv[1] == nullptr || argv[1][0] == L'\0') {
    std::wcerr << L"Usage: SubornoTsfCleanup.exe <install-directory> "
                  L"[--silent|--graceful-only|--delete-dlls]\n";
    return ERROR_INVALID_PARAMETER;
  }

  const std::filesystem::path installDirectory(argv[1]);
  const bool deleteDlls = argc >= 3 && _wcsicmp(argv[2], L"--delete-dlls") == 0;
  const bool silent = argc >= 3 && _wcsicmp(argv[2], L"--silent") == 0;
  const bool gracefulOnly = argc >= 3 && _wcsicmp(argv[2], L"--graceful-only") == 0;
  if (argc > 3 || (argc >= 3 && !deleteDlls && !silent && !gracefulOnly) ||
      (silent && gracefulOnly)) {
    return ERROR_INVALID_PARAMETER;
  }
  try {
    if (deleteDlls) {
      return static_cast<int>(DeleteSubornoTsfDlls(installDirectory));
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
