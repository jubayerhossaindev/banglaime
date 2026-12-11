// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <msctf.h>
#include <restartmanager.h>
#include <shellapi.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "../engine/Types.h"
#include "../tsf/Define.h"
#include "../tsf/Globals.h"
#include "../tsf/RegKey.h"
#include "../tsf/SettingsStore.h"
#include "../tsf/Theme.h"
#include "AboutWindow.h"
#include "AppController.h"
#include "LayoutEditorWindow.h"
#include "OskWindow.h"
#include "SettingsWindow.h"
#include "SyncTypeWindow.h"
#include "ThemeDraw.h"
#include "ThemedMenu.h"
#include "TopbarWindow.h"
#include "app_resource.h"

namespace {

using suborno::engine::LayoutId;
using suborno::engine::SettingsState;
using suborno::engine::ThemeId;
using suborno::engine::TypingStyle;
using suborno::tsf::RegKey;
using suborno::tsf::SettingsStore;

constexpr UINT WM_TRAY_ICON = WM_APP + 101;
constexpr UINT IDM_TRAY_SHOW_OSK = IDM_TRAY_OPEN + 1;
constexpr wchar_t kTrayClassName[] = L"SubornoIME_TrayHostWindow";
constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"SubornoIME";
constexpr wchar_t kSingleProfileMigrationValue[] = L"SingleProfileMigrationComplete";
constexpr wchar_t kInstallOwnerValueName[] = L"MachineInstallOwner";
constexpr wchar_t kInstallOwnerValue[] = L"{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}";

// Activate the default Suborno profile once for the real interactive user.
// The installer is machine-wide and may have been elevated with another
// administrator account, so profile enablement belongs in the user's session.
bool ActivateInitialProfileForUser() {
  RegKey existingSettings;
  if (existingSettings.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_QUERY_VALUE) ==
      ERROR_SUCCESS) {
    DWORD migrationComplete = 0;
    if (existingSettings.QueryDword(kSingleProfileMigrationValue, migrationComplete) ==
            ERROR_SUCCESS &&
        migrationComplete == 1) {
      return true;
    }
  }

  const HRESULT comInitialization = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool shouldUninitializeCom =
      comInitialization == S_OK || comInitialization == S_FALSE;
  if (FAILED(comInitialization) && comInitialization != RPC_E_CHANGED_MODE) {
    return false;
  }

  ITfInputProcessorProfileMgr* profileManager = nullptr;
  HRESULT activationResult = CoCreateInstance(
      CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
      IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profileManager));
  if (SUCCEEDED(activationResult) && profileManager) {
    activationResult = profileManager->ActivateProfile(
        TF_PROFILETYPE_INPUTPROCESSOR, TEXTSERVICE_LANGID, suborno::tsf::SubornoTSFCLSID,
        suborno::tsf::GuidProfileBornoPhonetic, nullptr,
        TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE | TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE);
    profileManager->Release();
  } else if (SUCCEEDED(activationResult)) {
    activationResult = E_NOINTERFACE;
  }

  if (shouldUninitializeCom) {
    CoUninitialize();
  }

  if (FAILED(activationResult) || activationResult == S_FALSE) {
    return false;
  }

  RegKey userSettings;
  if (userSettings.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) ==
      ERROR_SUCCESS) {
    userSettings.SetDword(kSingleProfileMigrationValue, 1);
  }
  return true;
}

// Record the interactive account that owns this machine-wide installation.
// Inno Setup invokes this mode with its runasoriginaluser flag.
bool RegisterInstallOwnerForCurrentUser() {
  RegKey settings;
  if (settings.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) !=
      ERROR_SUCCESS) {
    return false;
  }
  return settings.SetString(kInstallOwnerValueName, kInstallOwnerValue) == ERROR_SUCCESS;
}

bool RequestRunningTrayHostToQuit() {
  HWND existing = FindWindowW(kTrayClassName, nullptr);
  if (!existing) return true;

  DWORD processId = 0;
  if (GetWindowThreadProcessId(existing, &processId) == 0 || processId == 0) {
    return FindWindowW(kTrayClassName, nullptr) == nullptr;
  }

  HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, processId);
  if (!process) {
    return FindWindowW(kTrayClassName, nullptr) == nullptr;
  }

  if (!PostMessageW(existing, WM_CLOSE, 0, 0)) {
    const DWORD alreadyExited = WaitForSingleObject(process, 0);
    CloseHandle(process);
    return alreadyExited == WAIT_OBJECT_0;
  }

  const DWORD waitResult = WaitForSingleObject(process, 15000);
  CloseHandle(process);
  return waitResult == WAIT_OBJECT_0;
}

// Append uninstall diagnostics outside the application directory so failed
// cleanup can be inspected after the uninstaller removes its own files.
void WriteUninstallCleanupDiagnostic(const std::wstring& message) {
  wchar_t temporaryDirectory[MAX_PATH + 1] = {};
  const DWORD directoryLength =
      GetTempPathW(static_cast<DWORD>(ARRAYSIZE(temporaryDirectory)), temporaryDirectory);
  if (directoryLength == 0 || directoryLength >= ARRAYSIZE(temporaryDirectory)) return;

  std::wstring logPath(temporaryDirectory, directoryLength);
  logPath += L"Suborno-UninstallCleanup.log";
  HANDLE logFile = CreateFileW(
      logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
      nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (logFile == INVALID_HANDLE_VALUE) return;

  SYSTEMTIME timestamp{};
  GetLocalTime(&timestamp);
  const std::wstring line =
      std::to_wstring(timestamp.wYear) + L"-" +
      std::to_wstring(timestamp.wMonth) + L"-" +
      std::to_wstring(timestamp.wDay) + L" " +
      std::to_wstring(timestamp.wHour) + L":" +
      std::to_wstring(timestamp.wMinute) + L":" +
      std::to_wstring(timestamp.wSecond) + L" " + message + L"\r\n";
  DWORD bytesWritten = 0;
  WriteFile(logFile, line.data(),
            static_cast<DWORD>(line.size() * sizeof(wchar_t)),
            &bytesWritten, nullptr);
  CloseHandle(logFile);
}

void RemoveUninstallCleanupDiagnostic() {
  wchar_t temporaryDirectory[MAX_PATH + 1] = {};
  const DWORD directoryLength =
      GetTempPathW(static_cast<DWORD>(ARRAYSIZE(temporaryDirectory)), temporaryDirectory);
  if (directoryLength == 0 || directoryLength >= ARRAYSIZE(temporaryDirectory)) return;
  std::wstring logPath(temporaryDirectory, directoryLength);
  logPath += L"Suborno-UninstallCleanup.log";
  DeleteFileW(logPath.c_str());
}

bool CleanupInstallOwnerDataForCurrentUser();

bool GetRestartManagerProcesses(DWORD sessionHandle,
                                std::vector<RM_PROCESS_INFO>& processes,
                                DWORD& rebootReasons) {
  for (int attempt = 0; attempt < 3; ++attempt) {
    UINT processInfoNeeded = 0;
    UINT processInfoCount = 0;
    rebootReasons = RmRebootReasonNone;

    DWORD result = RmGetList(
        sessionHandle, &processInfoNeeded, &processInfoCount, nullptr, &rebootReasons);
    if (result == ERROR_SUCCESS) {
      processes.clear();
      return true;
    }
    if (result != ERROR_MORE_DATA) {
      WriteUninstallCleanupDiagnostic(
          L"Restart Manager could not enumerate DLL users. Win32 error=" +
          std::to_wstring(result));
      return false;
    }

    processes.assign(processInfoNeeded, RM_PROCESS_INFO{});
    processInfoCount = processInfoNeeded;
    result = RmGetList(sessionHandle, &processInfoNeeded, &processInfoCount,
                       processes.data(), &rebootReasons);
    if (result == ERROR_SUCCESS) {
      processes.resize(processInfoCount);
      return true;
    }
    if (result != ERROR_MORE_DATA) {
      WriteUninstallCleanupDiagnostic(
          L"Restart Manager could not read DLL user details. Win32 error=" +
          std::to_wstring(result));
      return false;
    }
  }

  WriteUninstallCleanupDiagnostic(
      L"Restart Manager process list changed repeatedly during enumeration.");
  return false;
}

void LogRestartManagerProcesses(const std::vector<RM_PROCESS_INFO>& processes,
                                const wchar_t* heading) {
  WriteUninstallCleanupDiagnostic(heading);
  for (const RM_PROCESS_INFO& process : processes) {
    WriteUninstallCleanupDiagnostic(
        std::wstring(L"Process=") + process.strAppName +
        L", PID=" + std::to_wstring(process.Process.dwProcessId) +
        L", Restartable=" + (process.bRestartable ? L"yes" : L"no") +
        L", Status=" + std::to_wstring(static_cast<DWORD>(process.AppStatus)));
  }
}

bool UnregisterInstalledTsfServer(const std::filesystem::path& tsfDllPath) {
  const HRESULT comInitialization = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(comInitialization)) {
    WriteUninstallCleanupDiagnostic(
        L"COM initialization failed before TSF unregistration. HRESULT=" +
        std::to_wstring(static_cast<unsigned long>(comInitialization)));
    return false;
  }

  HMODULE tsfModule = LoadLibraryExW(tsfDllPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!tsfModule) {
    const DWORD error = GetLastError();
    CoUninitialize();
    WriteUninstallCleanupDiagnostic(
        L"SubornoTSF.dll could not be loaded for profile unregistration. Win32 error=" +
        std::to_wstring(error));
    return false;
  }

  using DllUnregisterServerFunction = HRESULT(STDAPICALLTYPE*)();
  const auto unregisterServer = reinterpret_cast<DllUnregisterServerFunction>(
      GetProcAddress(tsfModule, "DllUnregisterServer"));
  if (!unregisterServer) {
    const DWORD error = GetLastError();
    FreeLibrary(tsfModule);
    CoUninitialize();
    WriteUninstallCleanupDiagnostic(
        L"DllUnregisterServer export was not found. Win32 error=" +
        std::to_wstring(error));
    return false;
  }

  const HRESULT unregisterResult = unregisterServer();
  FreeLibrary(tsfModule);
  CoUninitialize();
  if (FAILED(unregisterResult)) {
    WriteUninstallCleanupDiagnostic(
        L"Suborno TSF profile/category/COM unregistration failed. HRESULT=" +
        std::to_wstring(static_cast<unsigned long>(unregisterResult)));
    return false;
  }

  WriteUninstallCleanupDiagnostic(
      L"Suborno TSF profiles, categories and COM class registration were removed.");
  return true;
}

// Unregistering a TSF profile does not unload its DLL from applications that
// already loaded the in-process text service. Use Restart Manager to request
// graceful shutdown, unregister the service, and restart restartable clients.
bool PrepareTsfDllForUninstall(bool silent) {
  WriteUninstallCleanupDiagnostic(L"Starting Restart Manager-based TSF uninstall preparation.");
  if (!RequestRunningTrayHostToQuit()) {
    WriteUninstallCleanupDiagnostic(
        L"Suborno tray process did not exit before uninstall preparation.");
    return false;
  }

  wchar_t modulePath[MAX_PATH + 1] = {};
  const DWORD modulePathLength =
      GetModuleFileNameW(nullptr, modulePath, static_cast<DWORD>(ARRAYSIZE(modulePath)));
  if (modulePathLength == 0 || modulePathLength >= ARRAYSIZE(modulePath)) {
    WriteUninstallCleanupDiagnostic(
        L"Suborno.exe path could not be resolved. Win32 error=" +
        std::to_wstring(GetLastError()));
    return false;
  }

  const std::filesystem::path tsfDllPath =
      std::filesystem::path(modulePath).parent_path() / L"SubornoTSF.dll";
  if (!std::filesystem::exists(tsfDllPath)) {
    WriteUninstallCleanupDiagnostic(L"SubornoTSF.dll is already absent; cleaning current-user data.");
    return CleanupInstallOwnerDataForCurrentUser();
  }

  DWORD sessionHandle = 0;
  wchar_t sessionKey[CCH_RM_SESSION_KEY + 1] = {};
  DWORD result = RmStartSession(&sessionHandle, 0, sessionKey);
  if (result != ERROR_SUCCESS) {
    WriteUninstallCleanupDiagnostic(
        L"Restart Manager session could not be started. Win32 error=" +
        std::to_wstring(result));
    return false;
  }

  bool sessionActive = true;
  const auto endSession = [&]() {
    if (sessionActive) {
      RmEndSession(sessionHandle);
      sessionActive = false;
    }
  };

  const std::wstring tsfDllPathString = tsfDllPath.native();
  LPCWSTR resources[] = {tsfDllPathString.c_str()};
  result = RmRegisterResources(sessionHandle, 1, resources, 0, nullptr, 0, nullptr);
  if (result != ERROR_SUCCESS) {
    WriteUninstallCleanupDiagnostic(
        L"SubornoTSF.dll could not be registered with Restart Manager. Win32 error=" +
        std::to_wstring(result));
    endSession();
    return false;
  }

  std::vector<RM_PROCESS_INFO> affectedProcesses;
  DWORD rebootReasons = RmRebootReasonNone;
  if (!GetRestartManagerProcesses(sessionHandle, affectedProcesses, rebootReasons)) {
    endSession();
    return false;
  }
  const bool hasAffectedProcesses = !affectedProcesses.empty();
  LogRestartManagerProcesses(affectedProcesses,
                             L"Restart Manager clients currently using SubornoTSF.dll:");

  if (hasAffectedProcesses) {
    std::wstring confirmation =
        L"Suborno IME is currently loaded by these applications:\r\n\r\n";
    for (const RM_PROCESS_INFO& process : affectedProcesses) {
      confirmation += L"• ";
      confirmation += process.strAppName;
      confirmation += process.bRestartable ? L" (will be restarted when supported)\r\n"
                                           : L" (may need to be reopened manually)\r\n";
    }
    confirmation +=
        L"\r\nSave your work. Windows will close these applications only if every "
        L"application using the keyboard service has registered for restart. If any "
        L"application cannot be restarted, Windows will not shut down any of them and "
        L"uninstall will be cancelled. Close those applications manually and retry.\r\n\r\n"
        L"Continue with uninstall?";

    if (!silent &&
        MessageBoxW(nullptr, confirmation.c_str(), L"Suborno IME Uninstall",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND) != IDYES) {
      WriteUninstallCleanupDiagnostic(
          L"User declined Restart Manager shutdown; uninstall was safely cancelled.");
      endSession();
      return false;
    }

    result = RmShutdown(sessionHandle, RmShutdownOnlyRegistered, nullptr);
    if (result != ERROR_SUCCESS) {
      WriteUninstallCleanupDiagnostic(
          L"Restart Manager could not complete an all-restartable graceful shutdown; no non-restartable client may be force-closed. Win32 error=" +
          std::to_wstring(result));
      RmRestart(sessionHandle, 0, nullptr);
      endSession();
      return false;
    }

    affectedProcesses.clear();
    if (!GetRestartManagerProcesses(sessionHandle, affectedProcesses, rebootReasons)) {
      RmRestart(sessionHandle, 0, nullptr);
      endSession();
      return false;
    }

    bool hasRunningClient = false;
    for (const RM_PROCESS_INFO& process : affectedProcesses) {
      if ((process.AppStatus & RmStatusRunning) != 0 ||
          (process.AppStatus & RmStatusErrorOnStop) != 0 ||
          process.AppStatus == RmStatusUnknown) {
        hasRunningClient = true;
        break;
      }
    }
    if (hasRunningClient) {
      LogRestartManagerProcesses(
          affectedProcesses,
          L"Restart Manager clients that remained active after graceful shutdown:");
      WriteUninstallCleanupDiagnostic(
          L"At least one process still uses SubornoTSF.dll; uninstall was cancelled.");
      RmRestart(sessionHandle, 0, nullptr);
      endSession();
      return false;
    }
  }

  if (!UnregisterInstalledTsfServer(tsfDllPath)) {
    RmRestart(sessionHandle, 0, nullptr);
    endSession();
    return false;
  }

  if (hasAffectedProcesses) {
    const DWORD restartResult = RmRestart(sessionHandle, 0, nullptr);
    if (restartResult != ERROR_SUCCESS) {
      WriteUninstallCleanupDiagnostic(
          L"One or more applications could not be restarted automatically. Win32 error=" +
          std::to_wstring(restartResult));
    } else {
      WriteUninstallCleanupDiagnostic(
          L"Restart Manager restarted applications registered for restart.");
    }
  }

  endSession();
  return CleanupInstallOwnerDataForCurrentUser();
}

// Delete only this installation's own user data. If UAC used credentials for
// another administrator, the owner marker will not match and no other user's
// registry or profile data will be touched.
bool CleanupInstallOwnerDataForCurrentUser() {
  WriteUninstallCleanupDiagnostic(L"Starting current-user uninstall cleanup.");

  RegKey settings;
  const LONG settingsOpenResult =
      settings.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_QUERY_VALUE);
  if (settingsOpenResult != ERROR_SUCCESS) {
    WriteUninstallCleanupDiagnostic(
        L"Owner settings key could not be opened. Win32 error=" +
        std::to_wstring(settingsOpenResult));
    return false;
  }

  std::wstring installOwner;
  const LONG ownerQueryResult = settings.QueryString(kInstallOwnerValueName, installOwner);
  if (ownerQueryResult != ERROR_SUCCESS) {
    WriteUninstallCleanupDiagnostic(
        L"Install-owner marker could not be read. Win32 error=" +
        std::to_wstring(ownerQueryResult));
    return false;
  }
  if (installOwner != kInstallOwnerValue) {
    WriteUninstallCleanupDiagnostic(
        L"Current account does not own this installation; user-data deletion was refused.");
    return false;
  }
  settings.Close();

  const DWORD appDataLength = GetEnvironmentVariableW(L"APPDATA", nullptr, 0);
  if (appDataLength == 0) {
    WriteUninstallCleanupDiagnostic(
        L"APPDATA environment variable is missing. Win32 error=" +
        std::to_wstring(GetLastError()));
    return false;
  }

  std::wstring appData(appDataLength, L'\0');
  const DWORD copiedLength =
      GetEnvironmentVariableW(L"APPDATA", appData.data(), appDataLength);
  if (copiedLength == 0 || copiedLength >= appDataLength) {
    WriteUninstallCleanupDiagnostic(
        L"APPDATA path could not be copied. Win32 error=" +
        std::to_wstring(GetLastError()));
    return false;
  }
  appData.resize(copiedLength);

  const std::filesystem::path userDataDirectory =
      std::filesystem::path(appData) / L"Suborno";
  std::error_code filesystemError;
  const std::uintmax_t removedDataItems =
      std::filesystem::remove_all(userDataDirectory, filesystemError);
  if (filesystemError) {
    WriteUninstallCleanupDiagnostic(
        L"APPDATA Suborno removal failed. Filesystem error=" +
        std::to_wstring(filesystemError.value()));
    return false;
  }
  if (std::filesystem::exists(userDataDirectory, filesystemError) || filesystemError) {
    WriteUninstallCleanupDiagnostic(
        L"APPDATA Suborno directory still exists after remove_all. Filesystem error=" +
        std::to_wstring(filesystemError.value()));
    return false;
  }
  WriteUninstallCleanupDiagnostic(
      L"APPDATA cleanup completed. Removed entries=" + std::to_wstring(removedDataItems));

  HKEY runKey = nullptr;
  LONG registryResult = RegOpenKeyExW(
      HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &runKey);
  if (registryResult == ERROR_SUCCESS) {
    registryResult = RegDeleteValueW(runKey, kRunValueName);
    RegCloseKey(runKey);
    if (registryResult != ERROR_SUCCESS && registryResult != ERROR_FILE_NOT_FOUND) {
      WriteUninstallCleanupDiagnostic(
          L"Suborno startup value deletion failed. Win32 error=" +
          std::to_wstring(registryResult));
      return false;
    }
  } else if (registryResult != ERROR_FILE_NOT_FOUND) {
    WriteUninstallCleanupDiagnostic(
        L"Current-user Run key could not be opened. Win32 error=" +
        std::to_wstring(registryResult));
    return false;
  }
  WriteUninstallCleanupDiagnostic(L"Suborno startup value cleanup completed.");

  const LONG settingsDeleteResult =
      RegDeleteTreeW(HKEY_CURRENT_USER, SUBORNO_REG_KEY);
  if (settingsDeleteResult != ERROR_SUCCESS &&
      settingsDeleteResult != ERROR_FILE_NOT_FOUND) {
    WriteUninstallCleanupDiagnostic(
        L"Recursive Suborno registry deletion failed. Win32 error=" +
        std::to_wstring(settingsDeleteResult));
    return false;
  }

  WriteUninstallCleanupDiagnostic(L"Current-user Suborno registry cleanup completed.");
  WriteUninstallCleanupDiagnostic(L"Current-user uninstall cleanup succeeded.");
  RemoveUninstallCleanupDiagnostic();
  return true;
}

class AppHost final : public suborno::app::IAppController {
 public:
  explicit AppHost(HINSTANCE hInst) : hInst_(hInst) {}

  bool Create() {
    settings_ = SettingsStore::Load();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = AppHost::TrayWndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kTrayClassName;
    RegisterClassExW(&wc);

    hwndHost_ = CreateWindowExW(0, kTrayClassName, L"Suborno IME Host", WS_OVERLAPPEDWINDOW,
                                0, 0, 0, 0, nullptr, nullptr, hInst_, this);
    if (!hwndHost_) return false;

    wmSettingsChanged_ = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);

    nid_.cbSize = sizeof(NOTIFYICONDATAW);
    nid_.hWnd = hwndHost_;
    nid_.uID = 1;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAY_ICON;
    nid_.hIcon = LoadIconW(hInst_, MAKEINTRESOURCEW(IDI_APP_ICON));
    Shell_NotifyIconW(NIM_ADD, &nid_);
    UpdateTrayTooltip();

    topbar_ = std::make_unique<suborno::app::TopbarWindow>(hInst_, this);
    settingsWin_ = std::make_unique<suborno::app::SettingsWindow>(hInst_, this);
    oskWin_ = std::make_unique<suborno::app::OskWindow>(hInst_, this);
    layoutWin_ = std::make_unique<suborno::app::LayoutEditorWindow>(hInst_, this);
    syncTypeWin_ = std::make_unique<suborno::app::SyncTypeWindow>(hInst_);
    aboutWin_ = std::make_unique<suborno::app::AboutWindow>(hInst_);

    topbar_->Create();
    return true;
  }

  void Shutdown() {
    if (topbar_) topbar_->Destroy();
    if (settingsWin_) settingsWin_->Destroy();
    if (oskWin_) oskWin_->Destroy();
    if (layoutWin_) layoutWin_->Destroy();
    if (syncTypeWin_) syncTypeWin_->Destroy();
    if (aboutWin_) aboutWin_->Destroy();
    Shell_NotifyIconW(NIM_DELETE, &nid_);
  }

  void ApplyStartupCommand(const std::wstring& cmdLine) {
    if (cmdLine.find(L"--settings") != std::wstring::npos) {
      ShowSettings();
    } else if (cmdLine.find(L"--osk") != std::wstring::npos) {
      ShowOsk();
    } else if (cmdLine.find(L"--tray") != std::wstring::npos) {
      if (topbar_ && settings_.topbarVisible) {
        topbar_->Show(true);
      }
    } else {
      settings_.topbarVisible = true;
      SettingsStore::Save(settings_);
      if (topbar_) topbar_->Show(true);
    }
  }

  // IAppController
  void ApplySettings(const SettingsState& newState,
                     bool updateAutoStart,
                     bool autoStartEnabled) override {
    settings_ = newState;
    suborno::engine::ClampSettings(settings_);
    SettingsStore::Save(settings_);
    if (updateAutoStart) {
      SetAutoStartEnabled(autoStartEnabled);
    }
    SettingsStore::NotifySettingsChanged();
    BroadcastRefreshToWindows();
  }

  bool IsAutoStartEnabled() const override {
    RegKey key;
    if (key.Open(HKEY_CURRENT_USER, kRunRegPath, KEY_READ) != ERROR_SUCCESS) return false;
    std::wstring val;
    return key.QueryString(kRunValueName, val) == ERROR_SUCCESS && !val.empty();
  }

  void ToggleImeEnabled() override {
    settings_.imeEnabled = !settings_.imeEnabled;
    PersistAndSync();
  }

  void SetLayoutAndStyle(LayoutId layout, TypingStyle style) override {
    settings_.currentLayout = layout;
    settings_.typingStyle = style;
    settings_.imeEnabled = true;
    PersistAndSync();
  }

  void SetTheme(ThemeId theme) override {
    settings_.theme = theme;
    PersistAndSync();
  }

  void ToggleShowCandidateWindow() override {
    settings_.showCandidateWindow = !settings_.showCandidateWindow;
    PersistAndSync();
  }

  void ToggleNextWordPrediction() override {
    settings_.nextWordPrediction = !settings_.nextWordPrediction;
    PersistAndSync();
  }

  void ClearLearntWords() override {
    SettingsStore::ClearLearntWords();
  }

  void ClearCandidateChoices() override {
    SettingsStore::ClearCandidateChoices();
    SettingsStore::NotifySettingsChanged();
  }

  void ShowSettings() override {
    if (settingsWin_) settingsWin_->Show(hwndHost_);
  }

  void ShowOsk() override {
    if (!oskWin_) return;
    if (!IsWindow(oskTargetWindow_)) CaptureOskInputTarget();
    oskWin_->Show(oskTargetWindow_, oskTargetFocusWindow_);
  }

  void ShowLayoutEditor() override {
    if (layoutWin_) layoutWin_->Show(settings_);
  }

  void ShowSyncType() override {
    if (syncTypeWin_) syncTypeWin_->Show(settings_.theme);
  }

  void ShowAbout() override {
    if (aboutWin_) aboutWin_->Show(settings_.theme, false);
  }

  void ShowLicenseViewer() override {
    if (aboutWin_) aboutWin_->Show(settings_.theme, true);
  }

  void OpenDocumentation() override {
    const std::wstring modDir = suborno::tsf::GetModuleDirectory(hInst_);
    const std::wstring docPaths[2] = {
        modDir + L"\\docs\\KEYBOARD_LAYOUTS.md",
        modDir + L"\\..\\..\\docs\\KEYBOARD_LAYOUTS.md",
    };
    for (const auto& p : docPaths) {
      if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) {
        ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
      }
    }
    ShowLicenseViewer();
  }

  void SwitchToTray() override {
    settings_.topbarVisible = false;
    PersistAndSync();
  }

  void ExitApp() override {
    PostQuitMessage(0);
  }

 private:
  void CaptureOskInputTarget() {
    const HWND foregroundWindow = GetForegroundWindow();
    if (!foregroundWindow) return;

    DWORD foregroundProcessId = 0;
    const DWORD foregroundThreadId =
        GetWindowThreadProcessId(foregroundWindow, &foregroundProcessId);
    if (foregroundThreadId == 0 || foregroundProcessId == GetCurrentProcessId()) return;

    oskTargetWindow_ = foregroundWindow;
    oskTargetFocusWindow_ = foregroundWindow;

    GUITHREADINFO threadInfo{};
    threadInfo.cbSize = sizeof(threadInfo);
    if (GetGUIThreadInfo(foregroundThreadId, &threadInfo) && threadInfo.hwndFocus &&
        (threadInfo.hwndFocus == foregroundWindow ||
         IsChild(foregroundWindow, threadInfo.hwndFocus))) {
      oskTargetFocusWindow_ = threadInfo.hwndFocus;
    }
  }

  void SetAutoStartEnabled(bool enable) {
    RegKey key;
    if (key.Create(HKEY_CURRENT_USER, kRunRegPath, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) return;
    if (enable) {
      wchar_t exePath[MAX_PATH] = {};
      if (GetModuleFileNameW(nullptr, exePath, ARRAYSIZE(exePath)) > 0) {
        const std::wstring cmd = std::wstring(L"\"") + exePath + L"\" --tray";
        key.SetString(kRunValueName, cmd);
      }
    } else {
      RegDeleteValueW(key.Get(), kRunValueName);
    }
  }

  void PersistAndSync() {
    SettingsStore::Save(settings_);
    SettingsStore::NotifySettingsChanged();
    BroadcastRefreshToWindows();
  }

  void BroadcastRefreshToWindows() {
    UpdateTrayTooltip();
    if (topbar_) topbar_->UpdateFromSettings(settings_);
    if (oskWin_) oskWin_->UpdateFromSettings(settings_);
    if (settingsWin_) settingsWin_->RefreshTheme(settings_.theme);
    if (layoutWin_) layoutWin_->RefreshTheme(settings_.theme);
    if (syncTypeWin_) syncTypeWin_->RefreshTheme(settings_.theme);
    if (aboutWin_) aboutWin_->RefreshTheme(settings_.theme);
  }

  void UpdateTrayTooltip() {
    const std::wstring layoutName =
        suborno::app::draw::Utf8ToWide(suborno::engine::LayoutDisplayName(settings_.currentLayout));
    const std::wstring tip = std::wstring(L"Suborno IME - ") +
                             (settings_.imeEnabled ? L"Bangla" : L"English") +
                             L" (" + layoutName + L")";
    wcsncpy_s(nid_.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
  }

  void ShowTrayMenu() {
    // Capture the editor before TrackPopupMenu can activate the tray host.
    CaptureOskInputTarget();

    enum TrayCmd : UINT {
      T_SHOW_TOPBAR = 7001,
      T_SYNCTYPE,
      T_BORNO,
      T_AVRO,
      T_KHIPRO,
      T_NAT_NORM,
      T_NAT_TRAD,
      T_PROB_NORM,
      T_PROB_TRAD,
      T_ENC_UNI,
      T_LAYOUT_EDITOR,
      T_SUGG_BAR,
      T_NEXT_WORD,
      T_SETTINGS,
      T_OSK,
      T_LICENSE,
      T_EXIT,
    };

    const bool isNat = (settings_.currentLayout == LayoutId::National);
    const bool isProb = (settings_.currentLayout == LayoutId::Probhat);
    const bool isTrad = (settings_.typingStyle == TypingStyle::Traditional);

    std::vector<suborno::app::ThemedMenuItem> items{
        suborno::app::ThemedMenuItem::Action(T_SHOW_TOPBAR, L"Show Topbar", settings_.topbarVisible),
        suborno::app::ThemedMenuItem::Action(T_SYNCTYPE, L"SyncType"),
        suborno::app::ThemedMenuItem::Submenu(L"Keyboard Layout", {
            suborno::app::ThemedMenuItem::Action(T_BORNO, L"Borno", false,
                                                 settings_.currentLayout == LayoutId::BornoPhonetic),
            suborno::app::ThemedMenuItem::Action(T_AVRO, L"Avro", false,
                                                 settings_.currentLayout == LayoutId::AvroPhonetic),
            suborno::app::ThemedMenuItem::Action(T_KHIPRO, L"Khipro", false,
                                                 settings_.currentLayout == LayoutId::Khipro),
            suborno::app::ThemedMenuItem::Submenu(L"National", {
                suborno::app::ThemedMenuItem::Action(T_NAT_NORM, L"Normal", false, isNat && !isTrad),
                suborno::app::ThemedMenuItem::Action(T_NAT_TRAD, L"Traditional", false, isNat && isTrad),
            }),
            suborno::app::ThemedMenuItem::Submenu(L"Probhat", {
                suborno::app::ThemedMenuItem::Action(T_PROB_NORM, L"Normal", false, isProb && !isTrad),
                suborno::app::ThemedMenuItem::Action(T_PROB_TRAD, L"Traditional", false, isProb && isTrad),
            }),
        }),
        suborno::app::ThemedMenuItem::Submenu(L"Encoding", {
            suborno::app::ThemedMenuItem::Action(T_ENC_UNI, L"Unicode", false, true),
        }),
        suborno::app::ThemedMenuItem::Action(T_LAYOUT_EDITOR, L"Keyboard Layout Editor"),
        suborno::app::ThemedMenuItem::Separator(),
        suborno::app::ThemedMenuItem::Submenu(L"Suggestion Bar", {
            suborno::app::ThemedMenuItem::Action(T_SUGG_BAR, L"Show Suggestion Bar",
                                                 settings_.showCandidateWindow),
            suborno::app::ThemedMenuItem::Action(T_NEXT_WORD, L"Next Word Prediction",
                                                 settings_.nextWordPrediction),
        }),
        suborno::app::ThemedMenuItem::Action(T_SETTINGS, L"Settings..."),
        suborno::app::ThemedMenuItem::Action(T_OSK, L"On-Screen Keyboard"),
        suborno::app::ThemedMenuItem::Action(T_LICENSE, L"License & Credits..."),
        suborno::app::ThemedMenuItem::Separator(),
        suborno::app::ThemedMenuItem::Action(T_EXIT, L"Exit"),
    };

    POINT pt{};
    GetCursorPos(&pt);
    const auto& pal = suborno::tsf::GetThemePalette(settings_.theme);
    const UINT cmd = suborno::app::ThemedMenu::Track(hInst_, hwndHost_, pt, items, pal, true, 210);

    switch (cmd) {
      case T_SHOW_TOPBAR:
        settings_.topbarVisible = !settings_.topbarVisible;
        PersistAndSync();
        break;
      case T_SYNCTYPE:      ShowSyncType(); break;
      case T_BORNO:         SetLayoutAndStyle(LayoutId::BornoPhonetic, TypingStyle::Normal); break;
      case T_AVRO:          SetLayoutAndStyle(LayoutId::AvroPhonetic, TypingStyle::Normal); break;
      case T_KHIPRO:        SetLayoutAndStyle(LayoutId::Khipro, TypingStyle::Normal); break;
      case T_NAT_NORM:      SetLayoutAndStyle(LayoutId::National, TypingStyle::Normal); break;
      case T_NAT_TRAD:      SetLayoutAndStyle(LayoutId::National, TypingStyle::Traditional); break;
      case T_PROB_NORM:     SetLayoutAndStyle(LayoutId::Probhat, TypingStyle::Normal); break;
      case T_PROB_TRAD:     SetLayoutAndStyle(LayoutId::Probhat, TypingStyle::Traditional); break;
      case T_LAYOUT_EDITOR: ShowLayoutEditor(); break;
      case T_SUGG_BAR:      ToggleShowCandidateWindow(); break;
      case T_NEXT_WORD:     ToggleNextWordPrediction(); break;
      case T_SETTINGS:      ShowSettings(); break;
      case T_OSK:           ShowOsk(); break;
      case T_LICENSE:       ShowAbout(); break;
      case T_EXIT:          ExitApp(); break;
      default: break;
    }
  }

  static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppHost* self = nullptr;
    if (msg == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
      self = static_cast<AppHost*>(cs->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
      self = reinterpret_cast<AppHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (self->wmSettingsChanged_ != 0 && msg == self->wmSettingsChanged_) {
      self->settings_ = SettingsStore::Load();
      self->BroadcastRefreshToWindows();
      return 0;
    }

    switch (msg) {
      case WM_TRAY_ICON:
        if (lParam == WM_LBUTTONUP) {
          self->settings_.topbarVisible = true;
          self->PersistAndSync();
        } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
          self->ShowTrayMenu();
        }
        return 0;
      case WM_COMMAND:
        if (LOWORD(wParam) == IDM_TRAY_OPEN) {
          self->settings_.topbarVisible = true;
          self->PersistAndSync();
          self->ShowSettings();
          return 0;
        }
        if (LOWORD(wParam) == IDM_TRAY_SHOW_OSK) {
          self->CaptureOskInputTarget();
          self->ShowOsk();
          return 0;
        }
        break;
      case WM_CLOSE:
      case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
      default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
  }

  HINSTANCE hInst_ = nullptr;
  HWND hwndHost_ = nullptr;
  HWND oskTargetWindow_ = nullptr;
  HWND oskTargetFocusWindow_ = nullptr;
  NOTIFYICONDATAW nid_{};
  UINT wmSettingsChanged_ = 0;
  SettingsState settings_;

  std::unique_ptr<suborno::app::TopbarWindow> topbar_;
  std::unique_ptr<suborno::app::SettingsWindow> settingsWin_;
  std::unique_ptr<suborno::app::OskWindow> oskWin_;
  std::unique_ptr<suborno::app::LayoutEditorWindow> layoutWin_;
  std::unique_ptr<suborno::app::SyncTypeWindow> syncTypeWin_;
  std::unique_ptr<suborno::app::AboutWindow> aboutWin_;
};

}  // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrev*/, PWSTR lpCmdLine, int /*nCmdShow*/) {
  const std::wstring cmdLine = lpCmdLine ? lpCmdLine : L"";

  if (cmdLine.find(L"--register-install-owner") != std::wstring::npos) {
    return RegisterInstallOwnerForCurrentUser() ? 0 : 2;
  }
  if (cmdLine.find(L"--uninstall-cleanup") != std::wstring::npos) {
    return CleanupInstallOwnerDataForCurrentUser() ? 0 : 3;
  }
  if (cmdLine.find(L"--uninstall-prepare") != std::wstring::npos) {
    const bool silent = cmdLine.find(L"--silent") != std::wstring::npos;
    return PrepareTsfDllForUninstall(silent) ? 0 : 4;
  }

  if (cmdLine.find(L"--quit") != std::wstring::npos) {
    return RequestRunningTrayHostToQuit() ? 0 : 1;
  }

  HANDLE hMutex = CreateMutexW(nullptr, TRUE, SUBORNO_SINGLE_MUTEX);
  if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND existing = FindWindowW(kTrayClassName, nullptr);
    if (existing) {
      const UINT command = cmdLine.find(L"--osk") != std::wstring::npos
                               ? IDM_TRAY_SHOW_OSK
                               : IDM_TRAY_OPEN;
      PostMessageW(existing, WM_COMMAND, command, 0);
    }
    CloseHandle(hMutex);
    return 0;
  }

  // Make the installed IME available immediately without requiring the user
  // to select it manually with Win+Space on first launch.
  ActivateInitialProfileForUser();

  INITCOMMONCONTROLSEX icc{sizeof(INITCOMMONCONTROLSEX), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
  InitCommonControlsEx(&icc);

  AppHost host(hInstance);
  if (!host.Create()) {
    if (hMutex) CloseHandle(hMutex);
    return 1;
  }
  host.ApplyStartupCommand(cmdLine);

  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  host.Shutdown();
  if (hMutex) CloseHandle(hMutex);
  return static_cast<int>(msg.wParam);
}
