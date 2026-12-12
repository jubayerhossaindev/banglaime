// SPDX-License-Identifier: GPL-3.0-or-later
// Native Restart Manager helper used by the Suborno uninstaller.
// It closes applications that map Suborno TSF DLLs so the uninstaller can
// remove every installed file immediately, without scheduling reboot deletion.

#include <windows.h>
#include <restartmanager.h>

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <iostream>
#include <string>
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

  RestartManagerSession(const RestartManagerSession&) = delete;
  RestartManagerSession& operator=(const RestartManagerSession&) = delete;

  [[nodiscard]] DWORD status() const noexcept { return status_; }
  [[nodiscard]] DWORD handle() const noexcept { return handle_; }

 private:
  DWORD handle_{};
  DWORD status_{ERROR_INVALID_STATE};
  bool started_{};
};

DWORD GetAffectedProcesses(DWORD sessionHandle,
                           std::vector<RM_PROCESS_INFO>& processes) {
  processes.clear();

  for (unsigned int attempt = 0; attempt < 3; ++attempt) {
    UINT requiredCount = 0;
    UINT availableCount = 0;
    DWORD rebootReasons = 0;

    DWORD status = RmGetList(
        sessionHandle, &requiredCount, &availableCount, nullptr, &rebootReasons);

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
    status = RmGetList(sessionHandle, &requiredCount, &availableCount,
                       processes.data(), &rebootReasons);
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

// RmGetList may retain a process record after Restart Manager reports
// RmStatusStopped. Verify the exact process instance has exited before allowing
// deletion; this also prevents a reused PID from being mistaken for the old app.
DWORD IsOriginalProcessRunning(const RM_UNIQUE_PROCESS& process,
                               bool& isRunning) {
  isRunning = false;
  HANDLE processHandle = OpenProcess(
      SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
      FALSE, process.dwProcessId);
  if (processHandle == nullptr) {
    const DWORD error = GetLastError();
    if (error == ERROR_INVALID_PARAMETER) {
      return ERROR_SUCCESS;  // The original process no longer exists.
    }
    return error;
  }

  FILETIME creationTime{};
  FILETIME exitTime{};
  FILETIME kernelTime{};
  FILETIME userTime{};
  if (!GetProcessTimes(processHandle, &creationTime, &exitTime,
                       &kernelTime, &userTime)) {
    const DWORD error = GetLastError();
    CloseHandle(processHandle);
    return error;
  }

  if (CompareFileTime(&creationTime, &process.ProcessStartTime) != 0) {
    // The PID now belongs to a different process instance.
    CloseHandle(processHandle);
    return ERROR_SUCCESS;
  }

  const DWORD waitStatus = WaitForSingleObject(processHandle, 0);
  const DWORD waitError =
      waitStatus == WAIT_FAILED ? GetLastError() : ERROR_SUCCESS;
  CloseHandle(processHandle);
  if (waitStatus == WAIT_OBJECT_0) {
    return ERROR_SUCCESS;
  }
  if (waitStatus == WAIT_TIMEOUT) {
    isRunning = true;
    return ERROR_SUCCESS;
  }
  if (waitStatus == WAIT_FAILED) {
    return waitError;
  }
  return ERROR_GEN_FAILURE;
}

// RmShutdown initiates normal application shutdown. Poll both the RM resource
// list and the original process handles; a stopped RM record can remain in the
// list briefly after the app has closed its DLL and exited.
DWORD WaitForAffectedProcessesToExit(
    DWORD sessionHandle, std::vector<RM_PROCESS_INFO>& processes,
    DWORD timeoutMilliseconds) {
  const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
  DWORD lastQueryError = ERROR_SUCCESS;
  for (;;) {
    const DWORD status = GetAffectedProcesses(sessionHandle, processes);
    if (status != ERROR_SUCCESS) {
      if (status != ERROR_BUSY && status != ERROR_SEM_TIMEOUT) {
        std::wcerr << L"RmGetList failed while verifying shutdown: "
                   << status << L"\n";
        return status;
      }
      lastQueryError = status;
    } else {
      lastQueryError = ERROR_SUCCESS;
      bool anyOriginalProcessRunning = false;
      for (const RM_PROCESS_INFO& process : processes) {
        bool isRunning = false;
        const DWORD processStatus =
            IsOriginalProcessRunning(process.Process, isRunning);
        if (processStatus != ERROR_SUCCESS) {
          std::wcerr << L"Could not verify process exit for PID "
                     << process.Process.dwProcessId << L": "
                     << processStatus << L"\n";
          return processStatus;
        }
        anyOriginalProcessRunning = anyOriginalProcessRunning || isRunning;
      }
      if (!anyOriginalProcessRunning) {
        return ERROR_SUCCESS;
      }
    }

    if (GetTickCount64() >= deadline) {
      if (lastQueryError != ERROR_SUCCESS) {
        std::wcerr << L"RmGetList remained temporarily unavailable after shutdown: "
                   << lastQueryError << L"\n";
      }
      return ERROR_TIMEOUT;
    }
    Sleep(100);
  }
}

DWORD FindSubornoTsfDlls(const std::filesystem::path& directory,
                          std::vector<std::wstring>& filePaths) {
  filePaths.clear();
  std::error_code error;
  const std::filesystem::file_status directoryStatus =
      std::filesystem::status(directory, error);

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
    const std::filesystem::directory_entry& entry = *iterator;
    const bool regularFile = entry.is_regular_file(error);
    if (error) {
      return error.value() > 0 ? static_cast<DWORD>(error.value()) : ERROR_ACCESS_DENIED;
    }

    if (regularFile) {
      const std::wstring filename = entry.path().filename().wstring();
      if (filename.size() >= 13 &&
          _wcsnicmp(filename.c_str(), L"SubornoTSF", 10) == 0 &&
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

DWORD DeleteSubornoTsfDlls(const std::filesystem::path& directory) {
  std::vector<std::wstring> filePaths;
  DWORD status = FindSubornoTsfDlls(directory, filePaths);
  if (status != ERROR_SUCCESS) {
    return status;
  }

  for (const std::wstring& filePath : filePaths) {
    std::error_code error;
    const bool removed = std::filesystem::remove(std::filesystem::path(filePath), error);
    if (error) {
      std::wcerr << L"Could not immediately delete TSF DLL: " << filePath
                 << L" (" << error.value() << L")\n";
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

std::wstring FormatAffectedProcesses(const std::vector<RM_PROCESS_INFO>& processes) {
  std::wstring output;
  for (const RM_PROCESS_INFO& process : processes) {
    if (!output.empty()) {
      output += L"\r\n";
    }
    output += L"* ";
    output += process.strAppName[0] != L'\0'
                  ? process.strAppName
                  : L"Unknown application";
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

int CloseTsfDllUsers(const std::filesystem::path& directory, bool silent) {
  std::vector<std::wstring> dllPaths;
  const DWORD enumerationStatus = FindSubornoTsfDlls(directory, dllPaths);
  if (enumerationStatus != ERROR_SUCCESS) {
    std::wcerr << L"Could not safely enumerate the Suborno installation directory: "
               << enumerationStatus << L"\n";
    return static_cast<int>(enumerationStatus);
  }
  if (dllPaths.empty()) {
    return ERROR_SUCCESS;
  }

  RestartManagerSession session;
  if (session.status() != ERROR_SUCCESS) {
    std::wcerr << L"RmStartSession failed: " << session.status() << L"\n";
    return static_cast<int>(session.status());
  }

  std::vector<LPCWSTR> resourcePaths;
  resourcePaths.reserve(dllPaths.size());
  for (const std::wstring& path : dllPaths) {
    resourcePaths.push_back(path.c_str());
  }

  DWORD status = RmRegisterResources(
      session.handle(), static_cast<UINT>(resourcePaths.size()),
      resourcePaths.data(), 0, nullptr, 0, nullptr);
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

  std::wcout << L"Closing applications that are using Suborno TSF DLLs:\n"
             << FormatAffectedProcesses(affectedProcesses) << L"\n";

  // First ask applications to close normally so users can save their work.
  status = RmShutdown(session.handle(), 0, nullptr);
  std::wcerr << L"RmShutdown returned status: " << status << L"\n";
  if (status != ERROR_SUCCESS && status != ERROR_FAIL_SHUTDOWN) {
    std::wcerr << L"Graceful RmShutdown failed: " << status << L"\n";
  }

  status = WaitForAffectedProcessesToExit(
      session.handle(), affectedProcesses, 5000);
  if (status != ERROR_SUCCESS && status != ERROR_TIMEOUT) {
    std::wcerr << L"Could not verify TSF DLL users after graceful shutdown: "
               << status << L"\n";
    return static_cast<int>(status);
  }
  if (status == ERROR_SUCCESS && affectedProcesses.empty()) {
    return ERROR_SUCCESS;
  }
  std::wcerr << L"Graceful shutdown did not release all Suborno TSF DLLs "
                L"within 5 seconds. Remaining processes:\n"
             << FormatAffectedProcesses(affectedProcesses) << L"\n";

  if (silent) {
    std::wcerr << L"Some applications are still using Suborno TSF DLLs. "
                  L"Close them and run uninstall again.\n"
               << FormatAffectedProcesses(affectedProcesses) << L"\n";
    return ERROR_BUSY;
  }

  std::wstring prompt =
      L"Some applications are still using Suborno's keyboard service:\r\n\r\n";
  prompt += FormatAffectedProcesses(affectedProcesses);
  prompt +=
      L"\r\n\r\nSave any open documents first.\r\n"
      L"\r\n"
      L"Yes: Force-close the remaining applications and continue uninstall.\r\n"
      L"No: Cancel uninstall so you can close them manually.\r\n\r\n"
      L"Force-closing may discard unsaved work.";

  const int choice = MessageBoxW(
      nullptr, prompt.c_str(), L"Suborno - Close applications",
      MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TASKMODAL);
  if (choice != IDYES) {
    return ERROR_CANCELLED;
  }

  status = RmShutdown(session.handle(), RmForceShutdown, nullptr);
  if (status != ERROR_SUCCESS && status != ERROR_FAIL_SHUTDOWN) {
    std::wcerr << L"Forced RmShutdown failed: " << status << L"\n";
  }

  status = GetAffectedProcesses(session.handle(), affectedProcesses);
  if (status != ERROR_SUCCESS) {
    std::wcerr << L"Could not verify TSF DLL users after forced shutdown: "
               << status << L"\n";
    return static_cast<int>(status);
  }

  if (!affectedProcesses.empty()) {
    std::wcerr << L"Windows still reports applications using the TSF DLLs:\n"
               << FormatAffectedProcesses(affectedProcesses) << L"\n";
    return ERROR_BUSY;
  }

  return ERROR_SUCCESS;
}

}  // namespace

int wmain(int argc, wchar_t* argv[]) {
  if (argc < 2 || argv[1] == nullptr || argv[1][0] == L'\0') {
    std::wcerr << L"Usage: SubornoTsfCleanup.exe <install-directory> [--silent|--delete-dlls]\n";
    return ERROR_INVALID_PARAMETER;
  }

  const std::filesystem::path installDirectory(argv[1]);
  const bool deleteDlls = argc >= 3 && _wcsicmp(argv[2], L"--delete-dlls") == 0;
  const bool silent = argc >= 3 && _wcsicmp(argv[2], L"--silent") == 0;
  if (argc > 3 || (argc >= 3 && !deleteDlls && !silent)) {
    return ERROR_INVALID_PARAMETER;
  }
  try {
    if (deleteDlls) {
      return static_cast<int>(DeleteSubornoTsfDlls(installDirectory));
    }
    return CloseTsfDllUsers(installDirectory, silent);
  } catch (const std::filesystem::filesystem_error& exception) {
    std::wcerr << L"Filesystem error while locating Suborno TSF DLLs: "
               << exception.what() << L"\n";
    return ERROR_PATH_NOT_FOUND;
  } catch (...) {
    std::wcerr << L"Unexpected failure while closing Suborno TSF DLL users.\n";
    return ERROR_UNHANDLED_EXCEPTION;
  }
}
