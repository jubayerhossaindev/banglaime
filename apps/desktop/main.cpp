// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h> // NOLINT(build/include_order): windows.h must precede other Windows headers

#include <commctrl.h> // NOLINT(build/include_order)
#include <msctf.h>    // NOLINT(build/include_order)
#include <objbase.h>  // NOLINT(build/include_order)
#include <shellapi.h> // NOLINT(build/include_order)
#include <winhttp.h>  // NOLINT(build/include_order)

#include <algorithm>
#include <array>
#include <cstdint>
#include <ctime>
#include <cwchar>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "../../src/core/common/Types.h"
#include "../../src/core/common/UpdateInfo.h"
#include "../../src/core/phonetic/Dictionary.h"
#include "AboutWindow.h"
#include "AppController.h"
#include "LayoutEditorWindow.h"
#include "OskWindow.h"
#include "SettingsWindow.h"
#include "SyncTypeWindow.h"
#include "Theme.h"
#include "ThemeDraw.h"
#include "ThemedMenu.h"
#include "TopbarWindow.h"
#include "WelcomeWindow.h"
#include "app_resource.h"
#include "registry/RegKey.h"
#include "tsf/Define.h"
#include "tsf/Globals.h"
#include "tsf/SettingsStore.h"

namespace {

using suborno::engine::LayoutId;
using suborno::engine::SettingsState;
using suborno::engine::ThemeId;
using suborno::engine::TypingStyle;
using suborno::tsf::RegKey;
using suborno::tsf::SettingsStore;

constexpr UINT WM_TRAY_ICON = WM_APP + 101;
constexpr UINT WM_FOREGROUND_CHANGED = WM_APP + 102;
constexpr UINT WM_UPDATE_CHECKED = WM_APP + 103;
constexpr UINT_PTR kForegroundRetryTimerId = 0x5B01;
constexpr UINT_PTR kDeliberateEnglishTimerId = 0x5B02;
constexpr UINT_PTR kFocusDebounceTimerId = 0x5B03;
constexpr UINT_PTR kUpdateCheckTimerId = 0x5B04;
// Bounded wait chain after a foreground change: a fresh app's TSF
// thread can take longer than one 500 ms retry to exist (CI flake:
// VS Code Khipro typed Roman after Top Bar select while the same
// sequence passed in Notepad/Chrome/Edge). This is a wait on the
// target thread's ready token (published at the end of its
// ActivateEx), not a blind re-activation: the token is checked
// before arming and before every retry, and the chain stops as
// soon as the target proves ready. Only a not-yet-ready target is
// re-activated. The chain stops at the last delay, only while the
// same window stays foreground, and OnForegroundChanged re-checks
// persisted Bangla mode on every retry, so an explicit
// English/mode-off choice is never overridden.
constexpr UINT kForegroundRetryDelaysMs[] = {500, 1500, 3000};
// Ctrl+Alt+B is owned by this host process through RegisterHotKey, not by
// the TSF key sink: a preserved key only reaches the thread where the
// Suborno profile is already active, so in an app still on the US layout
// the toggle never arrived (real-PC proof: mode off after restart,
// Ctrl+Alt+B in Notepad did nothing). RegisterHotKey is not a keyboard
// hook; the system delivers WM_HOTKEY to this window from any app.
constexpr int kToggleHotkeyId = 1;
constexpr wchar_t kTrayClassName[] = L"SubornoIME_TrayHostWindow";
constexpr DWORD kApplicationShutdownTimeoutMs = 5000;
// Foreground events can arrive in bursts for one focus change; ignore a
// repeat for the same window inside this window instead of reactivating.
constexpr ULONGLONG kForegroundReactivationDebounceMs = 750;
// Explorer/Search focus events fire for every internal focus change
// (rename edit, search box, address bar, file list) and each one used
// to run a full hidden FORSESSION activation. Focus activation is
// leading-edge first -- the rename edit's first focus activates
// immediately so the first keystroke is not delayed -- and a burst
// inside this window coalesces into one trailing-edge activation for
// the latest target, so the last focus is never dropped either. Only
// the Focus reason is debounced: explicit Top Bar select/toggle never
// enters this path, and foreground/retry reactivation is unaffected.
constexpr ULONGLONG kFocusReactivationDebounceMs = 400;

// Why OnForegroundChanged is running. The old bool conflated the
// bounded retry chain, settings-notify reactivation and Explorer
// focus, and the retry flag bypassed every debounce, so each focus
// change paid a full session activation.
enum class ActivationReason {
  Foreground,    // EVENT_SYSTEM_FOREGROUND: same-window debounce + retry chain.
  Focus,         // EVENT_OBJECT_FOCUS in Explorer/SearchApp: focus debounce.
  FocusTrailing, // Debounced focus burst maturing: activate the latest target.
  Retry,         // Retry chain / settings notify / pending-choice reactivation.
};

int RequestApplicationShutdown() {
  HWND existingWindow = FindWindowW(kTrayClassName, nullptr);
  if (!existingWindow)
    return 0;

  DWORD processId = 0;
  if (GetWindowThreadProcessId(existingWindow, &processId) == 0 || processId == 0) {
    return IsWindow(existingWindow) ? 1 : 0;
  }

  HANDLE processHandle = OpenProcess(SYNCHRONIZE, FALSE, processId);
  if (!PostMessageW(existingWindow, WM_CLOSE, 0, 0)) {
    if (processHandle)
      CloseHandle(processHandle);
    return IsWindow(existingWindow) ? 1 : 0;
  }

  if (processHandle) {
    const DWORD waitResult = WaitForSingleObject(processHandle, kApplicationShutdownTimeoutMs);
    CloseHandle(processHandle);
    return waitResult == WAIT_OBJECT_0 ? 0 : 1;
  }

  const ULONGLONG deadline = GetTickCount64() + kApplicationShutdownTimeoutMs;
  while (IsWindow(existingWindow) && GetTickCount64() < deadline) {
    Sleep(50);
  }
  return IsWindow(existingWindow) ? 1 : 0;
}
constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"SubornoIME";

// Opt-in watcher diagnostic (SUBORNO_WATCHER_LOG file in CI; separate
// from the TSF DLL diagnostic file so neither locks the other): one line per foreground decision
// so a target that stays Roman can be attributed to no event, a
// debounced event, mode-off, or an activation call that returned S_OK
// on the host thread without reaching the target. No file is written
// when the variable is unset (normal user runs).
void TraceWatcher(const wchar_t *decision, HWND foreground, HRESULT hr) noexcept {
  std::array<wchar_t, MAX_PATH> path{};
  const DWORD length =
      GetEnvironmentVariableW(L"SUBORNO_WATCHER_LOG", path.data(), static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size()) {
    return;
  }
  DWORD processId = 0;
  const DWORD threadId = foreground ? GetWindowThreadProcessId(foreground, &processId) : 0;
  // HKL/langid is a log field only, never a decision input: it reports
  // 0x0409 even while Bangla typing works (falsified discriminator).
  const LANGID targetLangId =
      threadId
          ? static_cast<LANGID>(reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(threadId)) & 0xFFFF)
          : 0;
  std::array<wchar_t, 320> line{};
  const int written = _snwprintf_s(
      line.data(), line.size(), _TRUNCATE,
      L"watcher decision=%ls hostPid=%lu hostTid=%lu hwnd=%llu pid=%lu tid=%lu "
      L"targetLangId=0x%04X hr=0x%08lX tick=%llu\r\n",
      decision, static_cast<unsigned long>(GetCurrentProcessId()),
      static_cast<unsigned long>(GetCurrentThreadId()),
      static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(foreground)),
      static_cast<unsigned long>(processId), static_cast<unsigned long>(threadId), targetLangId,
      static_cast<unsigned long>(hr), static_cast<unsigned long long>(GetTickCount64()));
  if (written <= 0) {
    return;
  }
  const HANDLE file = CreateFileW(path.data(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return;
  }
  // UTF-8 on disk: UTF-16 without a BOM rendered as NUL-separated
  // garbage in the CI log dump, hiding every watcher decision.
  std::array<char, 640> utf8{};
  const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, line.data(), written, utf8.data(),
                                             static_cast<int>(utf8.size()), nullptr, nullptr);
  if (utf8Length > 0) {
    DWORD bytesWritten = 0;
    WriteFile(file, utf8.data(), static_cast<DWORD>(utf8Length), &bytesWritten, nullptr);
  }
  CloseHandle(file);
}

// Experimental taskbar ENG/বাং hide (UNTESTED hypothesis, opt-in only):
// legacy desktop language bar ON with LangBar ShowStatus=Hidden may
// replace the modern taskbar switcher with a hidden legacy bar, so
// nothing shows. No Microsoft documentation promises this and it may
// affect every language's indicator; Settings says so in easy Bangla
// and keeps the ms-settings:taskbar button as the documented path.
// Host-only by design: this code lives in Suborno.exe, never in the
// TSF DLL. The previous Windows state is saved first under the same
// PreviousLangBar* values the standard hide uses, so opting out or
// uninstalling restores exactly what was there before.
bool ApplyExperimentalTaskbarHide() {
  RegKey subornoKey;
  if (subornoKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) !=
      ERROR_SUCCESS) {
    return false;
  }
  RegKey langBarKey;
  if (langBarKey.Create(HKEY_CURRENT_USER, L"Software\\Microsoft\\CTF\\LangBar",
                        KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  DWORD currentShowStatus = 0;
  const bool showStatusExisted =
      langBarKey.QueryDword(L"ShowStatus", currentShowStatus) == ERROR_SUCCESS;
  BOOL legacyEnabled = FALSE;
  if (SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, &legacyEnabled, 0) == FALSE) {
    return false;
  }
  constexpr DWORD kShowStatusHidden = 3;
  if (showStatusExisted && currentShowStatus == kShowStatusHidden && legacyEnabled != FALSE) {
    return true; // Already in the experimental state; no broadcast.
  }
  DWORD marker = 0;
  const bool hasSavedPrevious =
      subornoKey.QueryDword(L"PreviousLangBarShowStatusExisted", marker) == ERROR_SUCCESS;
  if (!hasSavedPrevious) {
    // Save the pre-experiment state before touching it; the Existed
    // flag goes last as the completeness marker, mirroring
    // SettingsStore, and is never overwritten afterwards.
    if (subornoKey.SetDword(L"PreviousLangBarShowStatus",
                            showStatusExisted ? currentShowStatus : 0) != ERROR_SUCCESS ||
        subornoKey.SetDword(L"PreviousLegacyLanguageBarEnabled", legacyEnabled ? 1u : 0u) !=
            ERROR_SUCCESS ||
        subornoKey.SetDword(L"PreviousLangBarShowStatusExisted", showStatusExisted ? 1u : 0u) !=
            ERROR_SUCCESS) {
      return false;
    }
  }
  if (!showStatusExisted || currentShowStatus != kShowStatusHidden) {
    if (langBarKey.SetDword(L"ShowStatus", kShowStatusHidden) != ERROR_SUCCESS) {
      return false;
    }
  }
  // BOOL by value cast to PVOID, not a pointer (see SettingsStore).
  if (SystemParametersInfoW(SPI_SETSYSTEMLANGUAGEBAR, 0,
                            reinterpret_cast<PVOID>(static_cast<uintptr_t>(TRUE)),
                            SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) == FALSE) {
    return false;
  }
  BOOL legacyAfter = FALSE;
  return SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, &legacyAfter, 0) != FALSE &&
         legacyAfter != FALSE;
}

// One entry point so startup, provisioning and Settings save can never
// fight: experimental opt-in owns the legacy bar ON state, otherwise
// the standard hide/show apply owns it.
void ApplyIndicatorForSettings(const SettingsState &settings) {
  if (settings.hideTaskbarIndicatorExperimental) {
    ApplyExperimentalTaskbarHide();
  } else {
    SettingsStore::ApplyLanguageIndicatorSetting(settings.hideLanguageIndicator, true);
  }
}

class AppHost final : public suborno::app::IAppController {
public:
  explicit AppHost(HINSTANCE hInst) : hInst_(hInst) {}

  bool Create() {
    settings_ = SettingsStore::Load();
    // Indicator first, before any window exists: hidden from the first
    // moment is the contract, and applying after topbar_->Create() left
    // a race where the Top Bar was already visible (and E2E already
    // asserting) while the legacy desktop bar was still ON. The
    // installer applies it too, but elevated, so this original-user
    // apply is the one that must land before anything shows.
    ApplyIndicatorForSettings(settings_);
    // StartAs is resolved exactly here, once per host/session start,
    // and nowhere else: LastState means the last persisted mode in both
    // directions (it used to force Bangla on, reviving Bangla after a
    // deliberate English choice and after restart), English/Bangla force
    // that mode at startup only. After startup an explicit user choice
    // (Top Bar, Ctrl+Alt+B, Win+Space back to Suborno) wins; no TSF
    // activation path re-applies StartAs per app.
    const bool startBangla =
        suborno::engine::ResolveStartAsImeEnabled(settings_.startAs, settings_.imeEnabled);
    const bool startModeChanged = settings_.imeEnabled != startBangla;
    settings_.imeEnabled = startBangla;
    if (!settings_.rememberLastLayout) {
      settings_.currentLayout = settings_.defaultLayout;
    }
    // Seed/repair SettingsRevision on every normal startup, not only on
    // the installer's --provision-input path or when the mode changed:
    // a missing revision (fresh/legacy) or an odd one (crashed writer)
    // is published stable here; a stable matching revision skips the
    // write, so this cannot churn. Without it every TSF thread paid a
    // full settings Load per keystroke until some unrelated Save.
    if (!SettingsStore::EnsureSettingsRevisionSeeded(settings_)) {
      OutputDebugStringW(L"Suborno: could not persist StartAs mode / seed revision at startup.\n");
    } else if (startModeChanged) {
      SettingsStore::NotifySettingsChanged();
    }
    lastPersistedSettings_ = settings_;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = AppHost::TrayWndProc;
    wc.hInstance = hInst_;
    wc.hIcon = LoadIconW(hInst_, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = kTrayClassName;
    RegisterClassExW(&wc);

    hwndHost_ = CreateWindowExW(0, kTrayClassName, L"Suborno IME Host", WS_OVERLAPPEDWINDOW, 0, 0,
                                0, 0, nullptr, nullptr, hInst_, this);
    if (!hwndHost_)
      return false;

    if (!RegisterHotKey(hwndHost_, kToggleHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'B')) {
      // Another application owns Ctrl+Alt+B; the Top Bar shield click
      // remains as the toggle path. Never silent.
      OutputDebugStringW(L"Suborno: Ctrl+Alt+B hotkey registration failed.\n");
    }

    wmSettingsChanged_ = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
    // Win+Space commit may produce no foreground event for the app the
    // user returns to (switcher UI is transient), so poll the pending
    // deliberate-English choice once a second; cheap and no keyboard
    // hook. (HKL is never polled for a decision: log field only.)
    SetTimer(hwndHost_, kDeliberateEnglishTimerId, 1000, nullptr);

    nid_.cbSize = sizeof(NOTIFYICONDATAW);
    nid_.hWnd = hwndHost_;
    nid_.uID = 1;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAY_ICON;
    nid_.hIcon = LoadIconW(hInst_, MAKEINTRESOURCEW(IDI_APP_ICON));
    Shell_NotifyIconW(NIM_ADD, &nid_);
    LoadUpdateManifest();
    UpdateTrayTooltip();
    MaybeShowUpdateBalloon();
    StartUpdateCheckAsync();
    SetTimer(hwndHost_, kUpdateCheckTimerId, 6 * 60 * 60 * 1000, nullptr);

    topbar_ = std::make_unique<suborno::app::TopbarWindow>(hInst_, this);
    settingsWin_ = std::make_unique<suborno::app::SettingsWindow>(hInst_, this);
    oskWin_ = std::make_unique<suborno::app::OskWindow>(hInst_, this);
    layoutWin_ = std::make_unique<suborno::app::LayoutEditorWindow>(hInst_, this);
    syncTypeWin_ = std::make_unique<suborno::app::SyncTypeWindow>(hInst_);
    aboutWin_ = std::make_unique<suborno::app::AboutWindow>(hInst_);
    welcomeWin_ = std::make_unique<suborno::app::WelcomeWindow>(hInst_, this);

    topbar_->Create();
    EnsureAutoStartConfigured();
    InstallForegroundHook();
    // First-run self-provision for this account: Setup started already
    // elevated ("Run as administrator") provisions the admin account,
    // not the user who actually signs in. Evidence-gated (generation
    // marker + profile enablement) and attempt-capped in Globals;
    // deliberate English is respected (enable-only, no default/activate).
    const HRESULT selfProvisionResult =
        suborno::tsf::SelfProvisionInputForCurrentUserIfNeeded(settings_.imeEnabled);
    if (FAILED(selfProvisionResult)) {
      // Bounded attempt failed or cap exhausted: do not immediately
      // retry the same heavy enable/default repair through the startup
      // activation paths below this session. The Top Bar stays usable
      // and an explicit layout/mode selection remains the repair.
      OutputDebugStringW(L"Suborno: first-run self-provision did not complete; see "
                         L"DefaultTipLastResult step code.\n");
    } else if (selfProvisionResult == S_OK) {
      // Provisioned now, including the session activation: repeating
      // ActivateLayoutProfile / install-session activation here would
      // duplicate the whole-desktop activation in the same startup.
      OutputDebugStringW(L"Suborno: first-run self-provision completed for this user.\n");
    } else {
      // Restore the session profile at startup, but only pull the foreground
      // app onto Suborno when Bangla mode is on.
      const HRESULT activationResult =
          suborno::tsf::ActivateLayoutProfile(settings_.currentLayout, settings_.imeEnabled);
      if (activationResult != S_OK) {
        OutputDebugStringW(L"Suborno: failed to restore the selected TSF profile at startup.\n");
      }
      // Install moment, silently: the installer re-arms a pending
      // session-activation request on every install and launches this
      // first user-context Suborno.exe; with Bangla mode on and the
      // default verified, activate Suborno for the whole session (Mozc
      // sequence) so already-open apps type Bangla too. The user only
      // changes layout and types; later Win+Space choices are respected
      // and ordinary startups never repeat this.
      const HRESULT sessionResult =
          suborno::tsf::ActivateSubornoSessionOnceAtInstall(settings_.imeEnabled);
      if (FAILED(sessionResult)) {
        OutputDebugStringW(L"Suborno: install session activation failed; see "
                           L"DefaultTipLastResult step code.\n");
      }
      if (settings_.imeEnabled && sessionResult != S_OK) {
        // No foreground event fires for the app that was already
        // foreground when the host started. Treat it as the first
        // foreground app; English/mode-off returns without activation.
        OnForegroundChanged(GetForegroundWindow());
      }
    }
    // Profile/language activation above can switch Windows back to the
    // legacy desktop bar (CI: SPI_GETSYSTEMLANGUAGEBAR=True after
    // install + host startup), and the shell can hold a stale visible
    // bar even when ShowStatus/SPI state already reads hidden/off
    // (real PC: bar stayed until sign-out). Force the live refresh
    // once per host startup: NotifyLangBarVisibility + SPI broadcast
    // re-assert the hidden state in the live shell instead of the
    // non-force early return that trusted registry state alone.
    ApplyIndicatorForSettings(settings_);
    return true;
  }

  void Shutdown() {
    if (hwndHost_) {
      UnregisterHotKey(hwndHost_, kToggleHotkeyId);
    }
    if (foregroundHook_) {
      UnhookWinEvent(foregroundHook_);
      foregroundHook_ = nullptr;
    }
    if (focusHook_) {
      UnhookWinEvent(focusHook_);
      focusHook_ = nullptr;
    }
    if (s_instance_ == this)
      s_instance_ = nullptr;
    if (topbar_)
      topbar_->Destroy();
    if (settingsWin_)
      settingsWin_->Destroy();
    if (oskWin_)
      oskWin_->Destroy();
    if (layoutWin_)
      layoutWin_->Destroy();
    if (syncTypeWin_)
      syncTypeWin_->Destroy();
    if (aboutWin_)
      aboutWin_->Destroy();
    if (welcomeWin_)
      welcomeWin_->Destroy();
    Shell_NotifyIconW(NIM_DELETE, &nid_);
    // Destroy the hidden tray host as well. This makes the window-based
    // shutdown fallback observable when PROCESS_SYNCHRONIZE access is denied.
    if (hwndHost_) {
      DestroyWindow(hwndHost_);
      hwndHost_ = nullptr;
    }
  }

  void ApplyStartupCommand(const std::wstring &cmdLine) {
    // Dedicated launch switches let the isolated Windows UI audit open every
    // existing native surface without relying on tray coordinates or changing
    // application settings. These switches expose existing windows only.
    if (cmdLine.find(L"--welcome") != std::wstring::npos) {
      ShowWelcome();
    } else if (cmdLine.find(L"--settings") != std::wstring::npos) {
      ShowSettings();
    } else if (cmdLine.find(L"--osk") != std::wstring::npos) {
      ShowOsk();
    } else if (cmdLine.find(L"--layout-editor") != std::wstring::npos) {
      ShowLayoutEditor();
    } else if (cmdLine.find(L"--synctype") != std::wstring::npos) {
      ShowSyncType();
    } else if (cmdLine.find(L"--license") != std::wstring::npos) {
      ShowLicenseViewer();
    } else if (cmdLine.find(L"--about") != std::wstring::npos) {
      ShowAbout();
    } else if (cmdLine.find(L"--tray") != std::wstring::npos) {
      if (topbar_ && settings_.topbarVisible) {
        topbar_->Show(true);
      }
    } else {
      // Paint first, persist second: double-click open must never show
      // an unpainted white bar while the registry save runs.
      ShowTopbarNow();
      if (!PersistAndSync()) {
        // PersistAndSync restores the last-known-good state and informs the
        // user.
      }
      // First launch only: --tray autostart and the audit switches above
      // never show the welcome surface.
      if (!WelcomeAlreadyShown())
        ShowWelcome();
    }
  }

  bool WelcomeAlreadyShown() {
    RegKey settingsKey;
    if (settingsKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) != ERROR_SUCCESS)
      return true; // cannot persist the marker; do not nag on every launch
    DWORD shown = 0;
    return settingsKey.QueryDword(L"WelcomeShown", shown) == ERROR_SUCCESS && shown != 0;
  }

  void ShowWelcome() {
    if (!welcomeWin_)
      return;
    welcomeWin_->Show(settings_.theme, settings_.currentLayout, settings_.typingStyle, [] {
      RegKey settingsKey;
      if (settingsKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) ==
          ERROR_SUCCESS) {
        settingsKey.SetDword(L"WelcomeShown", 1);
      }
    });
  }

  // IAppController
  bool ApplySettings(const SettingsState &newState, bool updateAutoStart,
                     bool autoStartEnabled) override {
    SettingsState candidate = newState;
    suborno::engine::ClampSettings(candidate);
    if (!SettingsStore::Save(candidate)) {
      const bool preferencesRestored = SettingsStore::Save(lastPersistedSettings_);
      if (preferencesRestored) {
        settings_ = lastPersistedSettings_;
      } else {
        settings_ = SettingsStore::Load();
        lastPersistedSettings_ = settings_;
      }
      SettingsStore::NotifySettingsChanged();
      BroadcastRefreshToWindows();
      MessageBoxW(hwndHost_,
                  preferencesRestored ? L"Suborno could not save your preferences. The "
                                        L"previous saved preferences were "
                                        L"restored; the Settings window will remain open so "
                                        L"you can retry or cancel."
                                      : L"Suborno could not save your preferences or restore "
                                        L"the previous registry values. "
                                        L"The current Windows user profile has been reloaded; "
                                        L"please review Settings.",
                  L"Suborno - Settings Not Saved", MB_OK | MB_ICONERROR);
      return false;
    }

    settings_ = candidate;
    lastPersistedSettings_ = settings_;
    if (settings_.hideTaskbarIndicatorExperimental) {
      ApplyExperimentalTaskbarHide();
    }
    if (updateAutoStart && !SetAutoStartEnabled(autoStartEnabled)) {
      MessageBoxW(hwndHost_,
                  L"Your other preferences were saved, but Windows could not "
                  L"update Suborno's "
                  L"startup registration. The Settings window will remain open "
                  L"so you can retry "
                  L"or cancel.",
                  L"Suborno - Startup Settings", MB_OK | MB_ICONERROR);
      SettingsStore::NotifySettingsChanged();
      BroadcastRefreshToWindows();
      return false;
    }

    SettingsStore::NotifySettingsChanged();
    lastForeground_ = nullptr;
    BroadcastRefreshToWindows();
    return true;
  }

  bool IsAutoStartEnabled() const override {
    RegKey key;
    if (key.Open(HKEY_CURRENT_USER, kRunRegPath, KEY_READ) != ERROR_SUCCESS)
      return false;
    std::wstring val;
    return key.QueryString(kRunValueName, val) == ERROR_SUCCESS && !val.empty();
  }

  void ToggleImeEnabled() override {
    settings_.imeEnabled = !settings_.imeEnabled;
    // Explicit session activation below replaces the self-notify
    // handler's foreground activation when turning on; turning off
    // needs no activation. External instances still get the broadcast.
    PersistAndSync(true);
    if (settings_.imeEnabled) {
      // Turning Bangla mode on (Ctrl+Alt+B hotkey or Top Bar shield) is
      // an explicit user action in whatever app is foreground, including
      // one still on the US layout where the TSF toggle never arrives.
      // Repairing only the default would leave that app Roman and the
      // toggle would look broken, so this explicit action activates
      // Suborno for the whole desktop session. The foreground watcher
      // then repeats hidden session activation for each newly
      // foreground app while Bangla mode stays on.
      const HRESULT activationResult = suborno::tsf::ActivateSubornoForWholeDesktopExplicitly();
      if (FAILED(activationResult)) {
        OutputDebugStringW(L"Suborno: explicit toggle-on session activation failed; see "
                           L"DefaultTipLastResult step code.\n");
      }
      // Host-side S_OK verifies only this host thread (GetActiveProfile),
      // never the target app's ActivateEx. Do not mark the foreground
      // window as already activated: clear the watcher debounce so the
      // queued foreground event for that window still runs the unified
      // no-language-request activation in the target's foreground moment.
      lastForeground_ = nullptr;
    }
  }

  void SetLayoutAndStyle(LayoutId layout, TypingStyle style) override {
    // Commit the requested layout and open Bangla mode before asking TSF to
    // activate the profile. OnActivated and OnTestKeyDown both read HKCU; if
    // activation happens first, they can observe the old English/disabled
    // state and TSF may decline the very first keystroke.
    const SettingsState previousSettings = settings_;
    SettingsState candidateSettings = settings_;
    candidateSettings.currentLayout = layout;
    candidateSettings.typingStyle = style;
    candidateSettings.imeEnabled = true;
    suborno::engine::ClampSettings(candidateSettings);

    if (!SettingsStore::Save(candidateSettings)) {
      // Registry writes are a multi-value operation. Try to restore the full
      // previous snapshot instead of leaving a partially written candidate.
      const bool restored = SettingsStore::Save(previousSettings);
      settings_ = restored ? previousSettings : SettingsStore::Load();
      lastPersistedSettings_ = settings_;
      NotifySettingsChangedFromHost();
      BroadcastRefreshToWindows();
      MessageBoxW(hwndHost_,
                  restored ? L"Suborno could not save the selected layout. "
                             L"Your previous saved preferences "
                             L"were restored; no layout switch was attempted."
                           : L"Suborno could not save the selected layout or "
                             L"restore every previous setting. "
                             L"The current Windows user settings have been "
                             L"reloaded. Please review Settings "
                             L"before continuing.",
                  L"Suborno - Layout Not Saved", MB_OK | MB_ICONERROR);
      return;
    }

    settings_ = candidateSettings;
    lastPersistedSettings_ = candidateSettings;
    NotifySettingsChangedFromHost();
    BroadcastRefreshToWindows();

    // Layout switch on the single profile: HKCU + NotifySettingsChanged
    // above already carry the new internal layout to running instances
    // (registry watcher, OnSetFocus, per-keystroke reload). This is an
    // explicit user action, so the call also session-activates the
    // 0x0845 profile: clicking the Top Bar menu otherwise deactivates
    // Suborno in the foreground app (proven on the user PC, 2026-12-23).
    const HRESULT activationResult = suborno::tsf::ActivateLayoutProfile(layout, true, true, true);
    if (activationResult == S_OK) {
      // Same rule as toggle-on: host-side S_OK is controller-thread
      // evidence only, not target ActivateEx proof. Clear the watcher
      // debounce instead of remembering this window as activated, so
      // foreground returning from the Top Bar menu re-runs the unified
      // no-language-request activation while the target is foreground.
      lastForeground_ = nullptr;
      return;
    }

    // If TSF activation fails, restore both persisted preferences and the
    // previous profile. Do not leave the UI claiming a layout that is inactive.
    const bool settingsRestored = SettingsStore::Save(previousSettings);
    settings_ = settingsRestored ? previousSettings : SettingsStore::Load();
    lastPersistedSettings_ = settings_;
    NotifySettingsChangedFromHost();
    BroadcastRefreshToWindows();

    const HRESULT profileRestoreResult =
        suborno::tsf::ActivateLayoutProfile(settings_.currentLayout, settings_.imeEnabled);
    std::wstring message = L"Windows could not activate the selected Suborno keyboard layout. ";
    message += settingsRestored ? L"The previous saved preferences were restored. "
                                : L"Windows could not fully restore the previous saved "
                                  L"preferences. ";
    message += (profileRestoreResult == S_OK)
                   ? L"The previously saved TSF profile is active again."
                   : L"Windows also failed to reactivate the saved TSF profile.";
    message += L"\n\nActivation HRESULT (decimal): ";
    message += std::to_wstring(static_cast<long>(activationResult));
    if (profileRestoreResult != S_OK) {
      message += L"\nRecovery HRESULT (decimal): ";
      message += std::to_wstring(static_cast<long>(profileRestoreResult));
    }
    MessageBoxW(hwndHost_, message.c_str(), L"Suborno - TSF Activation Failed",
                MB_OK | MB_ICONERROR);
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
    // Without this, Top Bar "Clear Learnt Words" deleted only a legacy
    // file: no TSF instance was told, so in-memory next-word learning
    // survived in every open app.
    SettingsStore::NotifySettingsChanged();
  }

  void ClearCandidateChoices() override {
    SettingsStore::ClearCandidateChoices();
    SettingsStore::NotifySettingsChanged();
  }

  void ShowWelcomeAgain() override {
    ShowWelcome();
  }

  void ShowSettings() override {
    if (settingsWin_)
      settingsWin_->Show(hwndHost_);
  }

  void ShowOsk() override {
    if (oskWin_)
      oskWin_->Show();
  }

  void ShowLayoutEditor() override {
    if (layoutWin_)
      layoutWin_->Show(settings_);
  }

  void ShowSyncType() override {
    if (syncTypeWin_)
      syncTypeWin_->Show(settings_.theme);
  }

  void ShowAbout() override {
    if (aboutWin_)
      aboutWin_->Show(settings_.theme, false);
  }

  void ShowLicenseViewer() override {
    if (aboutWin_)
      aboutWin_->Show(settings_.theme, true);
  }

  void OpenDocumentation() override {
    const std::wstring modDir = suborno::tsf::GetModuleDirectory(hInst_);
    const std::wstring docPaths[2] = {
        modDir + L"\\docs\\KEYBOARD_LAYOUTS.md",
        modDir + L"\\..\\..\\docs\\KEYBOARD_LAYOUTS.md",
    };
    for (const auto &p : docPaths) {
      if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) {
        ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
      }
    }
    ShowLicenseViewer();
  }

  suborno::engine::UpdateInfo GetUpdateInfo() const override {
    return updateInfo_;
  }
  void SnoozeUpdate() override {
    updateSnoozedUntil_ = static_cast<std::int64_t>(std::time(nullptr)) + 7 * 24 * 3600;
    RegKey key;
    if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) == ERROR_SUCCESS) {
      key.SetString(L"UpdateSnoozedUntil", std::to_wstring(updateSnoozedUntil_));
    }
  }
  void StartUpdate() override {
    // Only on the user's explicit click, and only to a known address.
    // No silent download or install, ever.
    if (!updateInfo_.downloadUrl.empty()) {
      ShellExecuteW(nullptr, L"open",
                    suborno::app::draw::Utf8ToWide(updateInfo_.downloadUrl).c_str(), nullptr,
                    nullptr, SW_SHOWNORMAL);
    }
  }
  void SwitchToTray() override {
    settings_.topbarVisible = false;
    PersistAndSync();
  }

  void ExitApp() override {
    PostQuitMessage(0);
  }

private:
  // Local manifest framework: a future update server can drop
  // update-manifest.txt beside the exe (host-only, never the DLL).
  // Until then no file means no update claim and complete silence.
  void LoadUpdateManifest() {
    RegKey key;
    if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) == ERROR_SUCCESS) {
      std::wstring v;
      if (key.QueryString(L"UpdateSnoozedUntil", v) == ERROR_SUCCESS) {
        try {
          updateSnoozedUntil_ = std::stoll(v);
        } catch (...) {
        }
      }
    }
    const std::wstring path = suborno::tsf::GetModuleDirectory(hInst_) + L"\\update-manifest.txt";
    std::ifstream in(path);
    if (!in)
      return;
    std::ostringstream ss;
    ss << in.rdbuf();
    if (auto parsed = suborno::engine::ParseUpdateManifest(ss.str())) {
      parsed->currentVersion = updateInfo_.currentVersion;
      updateInfo_ = *parsed;
    }
  }
  void MaybeShowUpdateBalloon() {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    // Offline/unknown network state: stay quiet unless a manifest is
    // already present locally; ShouldNotifyUpdate enforces snooze.
    if (!suborno::engine::ShouldNotifyUpdate(updateInfo_, true, now, updateSnoozedUntil_))
      return;
    nid_.uFlags |= NIF_INFO;
    nid_.dwInfoFlags = NIIF_INFO;
    wcsncpy_s(nid_.szInfoTitle, L"সুবর্ণের নতুন সংস্করণ এসেছে", _TRUNCATE);
    const std::wstring body =
        suborno::app::draw::Utf8ToWide(suborno::engine::UpdateSummaryBangla(updateInfo_));
    wcsncpy_s(nid_.szInfo, body.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
    nid_.uFlags &= ~NIF_INFO;
  }
  // Auto check when internet is there: host-only background thread,
  // version check only, no typing/user data sent, offline = silence,
  // at most startup + every 6 hours, snooze honoured on show.
  void StartUpdateCheckAsync() {
    HWND host = hwndHost_;
    std::thread([host]() {
      std::string body;
      HINTERNET session = WinHttpOpen(L"SubornoIME-UpdateCheck", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
      if (!session)
        return;
      WinHttpSetTimeouts(session, 3000, 3000, 5000, 5000);
      HINTERNET connect =
          WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
      HINTERNET request =
          connect ? WinHttpOpenRequest(connect, L"GET",
                                       L"/repos/jubayerhossaindev/banglaime/releases/latest",
                                       nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       WINHTTP_FLAG_SECURE)
                  : nullptr;
      if (request &&
          WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                             0, 0) &&
          WinHttpReceiveResponse(request, nullptr)) {
        char buf[4096];
        DWORD read = 0;
        while (body.size() < 262144 && WinHttpReadData(request, buf, sizeof(buf), &read) &&
               read > 0) {
          body.append(buf, read);
        }
      }
      if (request)
        WinHttpCloseHandle(request);
      if (connect)
        WinHttpCloseHandle(connect);
      WinHttpCloseHandle(session);
      if (body.empty())
        return; // offline: stay quiet
      auto *parsed = new suborno::engine::UpdateInfo();
      if (auto info = suborno::engine::ParseGitHubReleaseJson(body)) {
        *parsed = *info;
        if (!PostMessageW(host, WM_UPDATE_CHECKED, 0, reinterpret_cast<LPARAM>(parsed))) {
          delete parsed;
        }
      } else {
        delete parsed;
      }
    }).detach();
  }
  bool WriteAutoStartRegistration(bool enable) {
    RegKey runKey;
    if (runKey.Create(HKEY_CURRENT_USER, kRunRegPath, KEY_READ | KEY_WRITE) != ERROR_SUCCESS)
      return false;
    if (enable) {
      wchar_t exePath[MAX_PATH] = {};
      const DWORD length = GetModuleFileNameW(nullptr, exePath, ARRAYSIZE(exePath));
      if (length == 0 || length >= ARRAYSIZE(exePath))
        return false;
      const std::wstring command = std::wstring(L"\"") + exePath + L"\" --tray";
      return runKey.SetString(kRunValueName, command) == ERROR_SUCCESS;
    }
    const LONG result = RegDeleteValueW(runKey.Get(), kRunValueName);
    return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
  }

  bool SetAutoStartEnabled(bool enable) {
    if (!WriteAutoStartRegistration(enable))
      return false;
    RegKey settingsKey;
    if (settingsKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) !=
        ERROR_SUCCESS)
      return false;
    return settingsKey.SetDword(L"AutoStartConfigured", 1) == ERROR_SUCCESS;
  }

  void EnsureAutoStartConfigured() {
    RegKey settingsKey;
    if (settingsKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) !=
        ERROR_SUCCESS) {
      OutputDebugStringW(L"Suborno: cannot open per-user settings to configure startup.\n");
      return;
    }
    DWORD configured = 0;
    const LONG queryResult = settingsKey.QueryDword(L"AutoStartConfigured", configured);
    if (queryResult == ERROR_SUCCESS) {
      // Respect a user's explicit opt-out; refresh the path only when enabled.
      if (IsAutoStartEnabled() && !WriteAutoStartRegistration(true)) {
        OutputDebugStringW(L"Suborno: failed to refresh the existing startup entry.\n");
      }
      return;
    }
    if (queryResult != ERROR_FILE_NOT_FOUND) {
      OutputDebugStringW(L"Suborno: cannot read the startup preference marker.\n");
      return;
    }
    // First launch: enable startup once and persist the marker only on success.
    if (WriteAutoStartRegistration(true)) {
      if (settingsKey.SetDword(L"AutoStartConfigured", 1) != ERROR_SUCCESS) {
        OutputDebugStringW(L"Suborno: failed to persist startup preference marker.\n");
      }
    } else {
      OutputDebugStringW(L"Suborno: failed to create default startup entry.\n");
    }
  }

  void NotifySettingsChangedFromHost() {
    suppressSelfSettingsNotify_ = true;
    SettingsStore::NotifySettingsChanged();
    suppressSelfSettingsNotify_ = false;
  }

  bool PersistAndSync(bool suppressSelfNotify = false) {
    if (!SettingsStore::Save(settings_)) {
      // Save writes multiple registry values. A failure may leave a partial
      // snapshot, so restore the last known-good values in HKCU as well.
      const bool preferencesRestored = SettingsStore::Save(lastPersistedSettings_);
      if (preferencesRestored) {
        settings_ = lastPersistedSettings_;
      } else {
        // The registry could not be restored completely; reload the actual
        // persisted state instead of pretending the old snapshot still won.
        settings_ = SettingsStore::Load();
        lastPersistedSettings_ = settings_;
      }
      if (suppressSelfNotify) {
        NotifySettingsChangedFromHost();
      } else {
        SettingsStore::NotifySettingsChanged();
      }
      MessageBoxW(hwndHost_,
                  preferencesRestored ? L"Suborno could not save this preference. The previous "
                                        L"saved preferences were "
                                        L"restored in the current Windows user profile."
                                      : L"Suborno could not save this preference or restore "
                                        L"the previous registry values. "
                                        L"The current Windows user profile has been reloaded; "
                                        L"please review Settings.",
                  L"Suborno - Preference Not Saved", MB_OK | MB_ICONERROR);
      BroadcastRefreshToWindows();
      return false;
    }

    lastPersistedSettings_ = settings_;
    if (suppressSelfNotify) {
      NotifySettingsChangedFromHost();
    } else {
      SettingsStore::NotifySettingsChanged();
    }
    lastForeground_ = nullptr;
    BroadcastRefreshToWindows();
    return true;
  }

  // Double-click/tray open must paint the Top Bar before any slower
  // work (registry save, settings broadcast, Settings window). The old
  // order ran PersistAndSync first, so on a busy 4 GB PC the bar could
  // sit unpainted/white while that work ran on the UI thread. Painting
  // first is safe: PersistAndSync still broadcasts afterwards, and
  // TopbarWindow skips the duplicate repaint when nothing visual
  // changed. If the save fails and restores a hidden state, the
  // broadcast hides the bar again.
  void ShowTopbarNow() {
    settings_.topbarVisible = true;
    if (!topbar_) {
      return;
    }
    const bool wasVisible = topbar_->IsVisible();
    topbar_->UpdateFromSettings(settings_);
    if (wasVisible) {
      // Explicit open also wakes a dimmed bar and repaints it now, even
      // when the settings themselves did not change.
      topbar_->Show(true);
    } else if (!topbar_->IsVisible()) {
      topbar_->Show(true);
    }
    if (!wasVisible) {
      // Create() reloads settings from the registry; re-apply the host
      // state so theme/layout match what PersistAndSync is about to save.
      topbar_->UpdateFromSettings(settings_);
    }
  }

  void BroadcastRefreshToWindows() {
    UpdateTrayTooltip();
    if (topbar_)
      topbar_->UpdateFromSettings(settings_);
    if (oskWin_)
      oskWin_->UpdateFromSettings(settings_);
    if (settingsWin_)
      settingsWin_->RefreshTheme(settings_.theme);
    if (layoutWin_)
      layoutWin_->RefreshTheme(settings_.theme);
    if (syncTypeWin_)
      syncTypeWin_->RefreshTheme(settings_.theme);
    if (aboutWin_)
      aboutWin_->RefreshTheme(settings_.theme);
  }

  void UpdateTrayTooltip() {
    const std::wstring layoutName =
        suborno::app::draw::Utf8ToWide(suborno::engine::LayoutDisplayName(settings_.currentLayout));
    const std::wstring tip = std::wstring(L"Suborno IME - ") +
                             (settings_.imeEnabled ? L"Bangla" : L"English") + L" (" + layoutName +
                             L")";
    if (tip == lastTrayTip_) {
      return;
    }
    lastTrayTip_ = tip;
    wcsncpy_s(nid_.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
  }

  void ShowTrayMenu() {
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
      T_ENGLISH,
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
        suborno::app::ThemedMenuItem::Toggle(T_SHOW_TOPBAR, L"Show Topbar",
                                             settings_.topbarVisible),
        suborno::app::ThemedMenuItem::Action(T_SYNCTYPE, L"SyncType"),
        suborno::app::ThemedMenuItem::Submenu(
            L"Keyboard Layout",
            {
                suborno::app::ThemedMenuItem::Action(
                    T_AVRO, L"Avro", false, settings_.currentLayout == LayoutId::AvroPhonetic),
                suborno::app::ThemedMenuItem::Action(T_KHIPRO, L"Khipro", false,
                                                     settings_.currentLayout == LayoutId::Khipro),
                suborno::app::ThemedMenuItem::Submenu(
                    L"National",
                    {
                        suborno::app::ThemedMenuItem::Action(T_NAT_NORM, L"Normal", false,
                                                             isNat && !isTrad),
                        suborno::app::ThemedMenuItem::Action(T_NAT_TRAD, L"Traditional", false,
                                                             isNat && isTrad),
                    }),
                suborno::app::ThemedMenuItem::Submenu(
                    L"Probhat",
                    {
                        suborno::app::ThemedMenuItem::Action(T_PROB_NORM, L"Normal", false,
                                                             isProb && !isTrad),
                        suborno::app::ThemedMenuItem::Action(T_PROB_TRAD, L"Traditional", false,
                                                             isProb && isTrad),
                    }),
            }),
        suborno::app::ThemedMenuItem::Action(T_ENGLISH, L"English", false, !settings_.imeEnabled,
                                             suborno::app::ThemedMenuIcon::English),
        suborno::app::ThemedMenuItem::Action(T_LAYOUT_EDITOR, L"Keyboard Layout Editor"),
        suborno::app::ThemedMenuItem::Separator(),
        suborno::app::ThemedMenuItem::Submenu(
            L"Suggestion Bar",
            {
                suborno::app::ThemedMenuItem::Toggle(T_SUGG_BAR, L"Show Suggestion Bar",
                                                     settings_.showCandidateWindow),
                suborno::app::ThemedMenuItem::Toggle(T_NEXT_WORD, L"Next Word Prediction",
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
    const auto &pal = suborno::tsf::GetThemePalette(settings_.theme);
    const UINT cmd = suborno::app::ThemedMenu::Track(hInst_, hwndHost_, pt, items, pal, true, 210);

    switch (cmd) {
    case T_SHOW_TOPBAR:
      settings_.topbarVisible = !settings_.topbarVisible;
      PersistAndSync();
      break;
    case T_SYNCTYPE:
      ShowSyncType();
      break;
    case T_AVRO:
      SetLayoutAndStyle(LayoutId::AvroPhonetic, TypingStyle::Normal);
      break;
    case T_KHIPRO:
      SetLayoutAndStyle(LayoutId::Khipro, TypingStyle::Normal);
      break;
    case T_NAT_NORM:
      SetLayoutAndStyle(LayoutId::National, TypingStyle::Normal);
      break;
    case T_NAT_TRAD:
      SetLayoutAndStyle(LayoutId::National, TypingStyle::Traditional);
      break;
    case T_PROB_NORM:
      SetLayoutAndStyle(LayoutId::Probhat, TypingStyle::Normal);
      break;
    case T_PROB_TRAD:
      SetLayoutAndStyle(LayoutId::Probhat, TypingStyle::Traditional);
      break;
    case T_ENGLISH:
      if (settings_.imeEnabled) {
        ToggleImeEnabled();
      }
      break;
    case T_LAYOUT_EDITOR:
      ShowLayoutEditor();
      break;
    case T_SUGG_BAR:
      ToggleShowCandidateWindow();
      break;
    case T_NEXT_WORD:
      ToggleNextWordPrediction();
      break;
    case T_SETTINGS:
      ShowSettings();
      break;
    case T_OSK:
      ShowOsk();
      break;
    case T_LICENSE:
      ShowAbout();
      break;
    case T_EXIT:
      ExitApp();
      break;
    default:
      break;
    }
  }

  // One-select cross-app contract: the user selects a Bangla layout
  // once in the Top Bar, then every newly foreground supported app
  // types Bangla without re-selection. CI proved a fresh app thread
  // does not reliably inherit the profile from the default item or a
  // pre-launch session activation, while hidden session activation
  // while that app is foreground loads the DLL in its thread. So while
  // Bangla mode is on, this watcher performs that hidden session
  // activation for each new foreground app. English/mode-off is the
  // user's explicit off state: no activation runs and the foreground
  // app keeps its current input method.
  // This is a WinEvent hook, not a keyboard hook; WINEVENT_OUTOFCONTEXT
  // means the callback is not mapped into the target process. Own
  // windows are included: CI #1199/#1200 proved the Layout Editor's
  // own edit control loses the profile on focus churn and, with own
  // process skipped, nothing reactivates it, so custom-rule typing
  // stayed Roman. Suborno's own surfaces must type Bangla too.
  void InstallForegroundHook() {
    s_instance_ = this;
    foregroundHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                      &AppHost::ForegroundEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (!foregroundHook_) {
      OutputDebugStringW(L"Suborno: failed to install the foreground WinEvent hook.\n");
    }
    // Explorer rename/search: F2 or search-box click creates the edit
    // focus inside the already-foreground Explorer window, so no
    // foreground event fires and activation never reaches that edit
    // (PC proof 2026-12-24: Win+Space fixed it, Top Bar select did not).
    // Watch focus too; the handler re-activates only for Explorer /
    // SearchApp, so other apps keep the proven foreground-only path.
    focusHook_ = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, nullptr,
                                 &AppHost::ForegroundEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
  }

  static void CALLBACK ForegroundEventProc(HWINEVENTHOOK /*hook*/, DWORD event, HWND hwnd,
                                           LONG idObject, LONG idChild, DWORD /*eventThread*/,
                                           DWORD /*eventTime*/) {
    const bool isFocus = event == EVENT_OBJECT_FOCUS;
    if (!isFocus &&
        (event != EVENT_SYSTEM_FOREGROUND || idObject != OBJID_WINDOW || idChild != CHILDID_SELF))
      return;
    if (isFocus && !hwnd)
      return;
    // Do not run COM activation inside the WinEvent callback: post to
    // the host window so activation runs on the host message loop and
    // a foreground event arriving during activation is queued, not lost.
    if (s_instance_ && s_instance_->hwndHost_)
      PostMessageW(s_instance_->hwndHost_, WM_FOREGROUND_CHANGED, reinterpret_cast<WPARAM>(hwnd),
                   isFocus ? 1 : 0);
  }

  static bool ProcessAlive(unsigned long pid) noexcept {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
      return false;
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(process, &code) != FALSE && code == STILL_ACTIVE;
    CloseHandle(process);
    return alive;
  }

  void CheckDeliberateEnglishChoice() {
    const HWND foreground = GetForegroundWindow();
    if (!foreground) {
      return;
    }
    DWORD processId = 0;
    const DWORD threadId = GetWindowThreadProcessId(foreground, &processId);
    if (threadId == 0) {
      return;
    }
    const SettingsState persisted = SettingsStore::Load();
    if (!persisted.imeEnabled) {
      return;
    }
    // Pending English choice, one packed token snapshot per timer
    // decision (pid+tick+generation in one registry value; the old
    // two-DWORD pair could tear, and its unconditional clear could
    // erase a newer choice). Same-pid foreground is the deactivated
    // app itself, so the user switched input inside it. Two guards
    // keep an app close from resolving as English (session CI: the
    // killed Notepad was still the dying foreground at the first timer
    // tick, mode flipped off, next .txt typed Roman): a
    // dead/invisible foreground window cancels the pending choice and
    // keeps Bangla, and a pending choice younger than 1500 ms is held,
    // not resolved -- a closing window leaves the foreground within
    // that window, a Win+Space switch stays. Every branch returns;
    // there is no HKL discriminator below any more (falsified: HKL
    // reports 0x0409 while Bangla typing works), so a young, stale or
    // just-cancelled choice can never flip English off a layout read,
    // and a dead-process cancel reactivates where the user landed.
    SettingsStore::PendingEnglishChoice pending;
    if (!SettingsStore::ReadPendingEnglishChoice(pending)) {
      return;
    }
    const std::uint32_t ageMs = suborno::tsf::settings_detail::PendingEnglishAgeMs(
        pending, static_cast<std::uint32_t>(GetTickCount64()));
    const auto reactivateForeground = [this, foreground, processId]() {
      if (processId != GetCurrentProcessId() && IsWindowVisible(foreground) &&
          foreground == GetForegroundWindow()) {
        OnForegroundChanged(foreground, ActivationReason::Retry);
      }
    };
    // Compare-and-swap clear of exactly this snapshot. False means a
    // newer choice superseded it (or the lock timed out): resolving the
    // stale snapshot anyway would flip or reactivate over that newer
    // choice, so the caller abandons this decision and the next timer
    // tick re-reads the live token.
    const auto clearPending = [foreground, &pending]() {
      if (SettingsStore::ClearPendingEnglishChoice(pending)) {
        return true;
      }
      TraceWatcher(L"pending-english-superseded", foreground, S_FALSE);
      return false;
    };
    if (pending.processId == GetCurrentProcessId()) {
      // Own host thread deactivated (Top Bar focus churn): never a user
      // English choice. CI watcher log proved this flipped mode off
      // after the Top Bar Avro click itself.
      if (!clearPending()) {
        return;
      }
      TraceWatcher(L"pending-english-own-host-cancel", foreground, S_FALSE);
      reactivateForeground();
      return;
    }
    if (pending.processId == processId) {
      if (ageMs >= 10000) {
        if (clearPending()) {
          TraceWatcher(L"pending-english-timer-stale", foreground, S_FALSE);
        }
        return;
      }
      if (!IsWindow(foreground) || !IsWindowVisible(foreground)) {
        if (clearPending()) {
          TraceWatcher(L"pending-english-dead-cancel", foreground, S_FALSE);
        }
        return;
      }
      if (ageMs < 1500) {
        TraceWatcher(L"pending-english-timer-hold", foreground, S_FALSE);
        return;
      }
      if (!clearPending()) {
        return;
      }
      settings_ = persisted;
      settings_.imeEnabled = false;
      if (SettingsStore::Save(settings_)) {
        SettingsStore::NotifySettingsChanged();
      }
      // The watcher may have reactivated Suborno before this
      // choice matured; deactivate the profile so Windows is
      // really on English and Win+Space back is a real
      // activation (see Globals.h).
      (void)suborno::tsf::DeactivateSubornoProfileForSession();
      TraceWatcher(L"pending-english-timer-same-pid", foreground, S_FALSE);
      lastForeground_ = nullptr;
      return;
    }
    // Other-pid foreground: the switcher, the Top Bar, or the app the
    // user landed on after closing/switching away from the deactivated
    // app. Dead pending process = app close (keep Bangla, activate
    // where the user landed); alive and young = hold until the choice
    // matures. Alive and matured with a DIFFERENT app foreground is
    // NOT proof of a deliberate English choice: switching to an
    // already-open app whose thread still has English active
    // deactivates Suborno in the app being left (still foreground at
    // delivery, so the pending write passes its guard) and produces
    // exactly this signature (real-PC proof 2026-12-25, latest
    // build: every app switch flipped Top Bar to English and Avro
    // had to be re-chosen, while CI -- fresh apps, previous app
    // killed -- only ever exercised the dead-process path). A
    // deliberate English choice keeps the same app foreground, so it
    // resolves on the same-pid path above; here the pending choice
    // is cancelled and Bangla activates where the user landed.
    if (!ProcessAlive(pending.processId)) {
      if (!clearPending()) {
        return;
      }
      TraceWatcher(L"pending-english-dead-process-cancel", foreground, S_FALSE);
      reactivateForeground();
      return;
    }
    if (ageMs >= 10000) {
      if (clearPending()) {
        TraceWatcher(L"pending-english-timer-stale", foreground, S_FALSE);
      }
      return;
    }
    if (ageMs < 1500) {
      TraceWatcher(L"pending-english-timer-other-fg-hold", foreground, S_FALSE);
      return;
    }
    if (!clearPending()) {
      return;
    }
    TraceWatcher(L"pending-english-timer-alive-other-fg-cancel", foreground, S_FALSE);
    lastForeground_ = nullptr;
    reactivateForeground();
  }

  // Target-thread ready proof: the foreground window's own TSF
  // thread published its token at the end of ActivateEx. Host-side
  // activation success alone never proved that thread ready.
  static bool TargetThreadIsReady(HWND foreground) {
    DWORD processId = 0;
    const DWORD threadId = GetWindowThreadProcessId(foreground, &processId);
    if (threadId == 0 || processId == 0) {
      return false;
    }
    SettingsStore::TargetReadyToken token;
    return SettingsStore::ReadTargetReady(token) &&
           suborno::tsf::settings_detail::IsTargetReady(token, processId, threadId);
  }

  void OnForegroundChanged(HWND foreground,
                           ActivationReason reason = ActivationReason::Foreground) {
    const bool isRetry = reason == ActivationReason::Retry;
    const bool isForeground = reason == ActivationReason::Foreground;
    if (!foreground) {
      return;
    }
    if (reactivatingForeground_) {
      // Never drop a foreground event that arrives while COM activation
      // pumps messages: remember the newest window and process it after.
      pendingForeground_ = foreground;
      TraceWatcher(L"pending", foreground, S_FALSE);
      return;
    }
    DWORD processId = 0;
    const DWORD foregroundThreadId = GetWindowThreadProcessId(foreground, &processId);
    if (foregroundThreadId == 0) {
      return;
    }
    // Reload persisted state: mode/layout can change through the TSF
    // toggle or another Suborno surface without this host seeing the
    // click. English/mode-off must never activate.
    SettingsState persisted = SettingsStore::Load();
    settings_.imeEnabled = persisted.imeEnabled;
    settings_.currentLayout = persisted.currentLayout;
    // Resolve a pending deliberate-English choice recorded by the DLL
    // at foreground Deactivate (Win+Space / Alt+Shift / mouse switch
    // and app close look identical there), from one packed token
    // snapshot (pid+tick+generation, one registry value). Same pid
    // foreground again: the user switched input inside that app --
    // persist English, Top Bar follows via settings notify, no
    // reactivation. Different pid with the deactivated app dead: it
    // closed -- keep Bangla and activate the new foreground app below.
    // Different pid with the deactivated app alive and the choice
    // matured (>=1500 ms): NOT proof of deliberate English -- an
    // app switch to an already-open English-thread app produces the
    // same signature (real-PC proof 2026-12-25). Cancel it and fall
    // through so Bangla activates in the new foreground app, exactly
    // as the timer resolves it. Young other-pid choices
    // hold with a bounded retry for this window, so a later cancel
    // still activates where the user landed. Stale pending (>10 s) is
    // dropped. Every clear is a compare-and-swap on this snapshot: a
    // newer choice that superseded it is never erased, and this stale
    // decision is abandoned (the timer re-reads the live token)
    // instead of flipping or reactivating over the newer choice.
    {
      SettingsStore::PendingEnglishChoice pending;
      if (SettingsStore::ReadPendingEnglishChoice(pending)) {
        const std::uint32_t ageMs = suborno::tsf::settings_detail::PendingEnglishAgeMs(
            pending, static_cast<std::uint32_t>(GetTickCount64()));
        const auto clearPending = [foreground, &pending]() {
          if (SettingsStore::ClearPendingEnglishChoice(pending)) {
            return true;
          }
          TraceWatcher(L"pending-english-superseded", foreground, S_FALSE);
          return false;
        };
        if (pending.processId == GetCurrentProcessId()) {
          // Own host deactivation is focus churn, not an English
          // choice: cancel and fall through so Bangla activation still
          // runs -- unless a newer choice superseded this snapshot.
          if (!clearPending()) {
            return;
          }
          TraceWatcher(L"pending-english-own-host-cancel", foreground, S_FALSE);
        } else if (!isForeground && ageMs < 10000 && pending.processId == processId) {
          // Retry chain for the deactivated window: never reactivate
          // Bangla over a pending choice, and never resolve it from a
          // retry (a closed window's retry carries the same pid). The
          // deliberate-English timer resolves same-pid foreground.
          TraceWatcher(L"pending-english-retry-hold", foreground, S_FALSE);
          return;
        } else if (pending.processId != processId && ageMs < 10000 &&
                   ProcessAlive(pending.processId)) {
          if (ageMs < 1500) {
            TraceWatcher(L"pending-english-other-fg-hold", foreground, S_FALSE);
            if (isForeground && hwndHost_) {
              // No second foreground event follows for this window;
              // revisit it through the bounded retry chain once the
              // pending choice resolves or cancels.
              retryForeground_ = foreground;
              foregroundRetryIndex_ = 0;
              SetTimer(hwndHost_, kForegroundRetryTimerId, kForegroundRetryDelaysMs[0], nullptr);
            }
            return;
          }
          if (!clearPending()) {
            return;
          }
          TraceWatcher(L"pending-english-other-pid-alive-cancel", foreground, S_FALSE);
          lastForeground_ = nullptr;
          // Fall through: mode stays Bangla and the activation below
          // brings Suborno into this foreground app.
        } else {
          if (!clearPending()) {
            return;
          }
          if (isForeground && IsWindow(foreground) && foreground == GetForegroundWindow() &&
              ageMs < 10000 && pending.processId == processId && persisted.imeEnabled) {
            settings_ = persisted;
            settings_.imeEnabled = false;
            if (SettingsStore::Save(settings_)) {
              SettingsStore::NotifySettingsChanged();
            }
            // The watcher may have reactivated Suborno before this
            // choice matured; deactivate the profile so Windows is
            // really on English and Win+Space back is a real
            // activation (see Globals.h).
            (void)suborno::tsf::DeactivateSubornoProfileForSession();
            TraceWatcher(L"pending-english-same-pid", foreground, S_FALSE);
            lastForeground_ = nullptr;
            return;
          }
          const wchar_t *decision = L"pending-english-same-pid-inactive";
          if (ageMs >= 10000) {
            decision = L"pending-english-stale";
          } else if (pending.processId != processId) {
            decision = L"pending-english-other-pid-close";
          }
          TraceWatcher(decision, foreground, S_FALSE);
        }
      }
    }
    if (!settings_.imeEnabled) {
      // Do not remember the window: enabling Bangla and refocusing it must
      // still trigger activation.
      TraceWatcher(L"mode-off", foreground, S_FALSE);
      lastForeground_ = nullptr;
      return;
    }
    // No HKL discriminator here any more. It flipped English when a
    // previously Bangla-observed window foregrounded with a non-Bangla
    // HKL, but HKL is falsified as a decision signal: it reports
    // 0x0409 even while Bangla typing works, and a recycled HWND could
    // inherit a stale "was Bangla" verdict and flip a fresh app. The
    // deliberate-English signals are the profile-activation sink, the
    // langprofile deactivation and the pending choice resolved above;
    // the foreground langid survives only as the targetLangId field in
    // the watcher log. Residual: a mouse-switcher English choice whose
    // sinks were all guard-rejected (shell foreground, no gesture) is
    // no longer learned here either -- the SwitchContextProbe evidence
    // decides any future guard widening, not an HKL guess.
    const ULONGLONG now = GetTickCount64();
    if (reason == ActivationReason::Focus &&
        now - lastFocusActivationTick_ < kFocusReactivationDebounceMs) {
      // Burst coalescing: remember the latest target and arm one
      // trailing-edge timer for the end of the debounce window. The
      // deadline is fixed by the last activation, not extended by
      // each event, so continuous focus churn cannot starve the
      // trailing activation. Mode-off and pending-choice resolution
      // above already ran for this event, and the trailing call
      // re-checks both, so deferring only the COM activation loses
      // no decision.
      pendingFocusForeground_ = foreground;
      if (!focusDebounceTimerArmed_ && hwndHost_) {
        const ULONGLONG remainingMs =
            kFocusReactivationDebounceMs - (now - lastFocusActivationTick_);
        focusDebounceTimerArmed_ = SetTimer(hwndHost_, kFocusDebounceTimerId,
                                            static_cast<UINT>(remainingMs), nullptr) != 0;
      }
      TraceWatcher(L"focus-debounced", foreground, S_FALSE);
      return;
    }
    if (reason == ActivationReason::Foreground && foreground == lastForeground_ &&
        now - lastForegroundActivationTick_ < kForegroundReactivationDebounceMs) {
      TraceWatcher(L"debounced", foreground, S_FALSE);
      return;
    }
    lastForeground_ = foreground;
    lastForegroundActivationTick_ = now;
    if (reason == ActivationReason::Focus || reason == ActivationReason::FocusTrailing) {
      lastFocusActivationTick_ = now;
    } else if (pendingFocusForeground_ == foreground && hwndHost_) {
      // A foreground/retry activation for the same window supersedes
      // the pending trailing focus activation.
      pendingFocusForeground_ = nullptr;
      if (focusDebounceTimerArmed_) {
        KillTimer(hwndHost_, kFocusDebounceTimerId);
        focusDebounceTimerArmed_ = false;
      }
    }
    // Guard against re-entry if the COM activation pumps messages and a
    // queued foreground event is delivered inside the call.
    reactivatingForeground_ = true;
    const HRESULT activationResult =
        suborno::tsf::ActivateSubornoForForegroundApp(settings_.imeEnabled);
    reactivatingForeground_ = false;
    TraceWatcher(isRetry ? L"retry-result" : (isForeground ? L"result" : L"focus-result"),
                 foreground, activationResult);
    if (isForeground && hwndHost_ && TargetThreadIsReady(foreground)) {
      // Target thread already proved ready (its ActivateEx finished
      // and published the token): no wait chain, no duplicate
      // session activation against an already-ready thread.
      TraceWatcher(L"target-ready", foreground, S_OK);
      retryForeground_ = nullptr;
      foregroundRetryIndex_ = 0;
    } else if (isForeground && hwndHost_) {
      // A fresh app's foreground event can fire before its TSF thread
      // manager/input context exists, so the first activation may not
      // reach it and no second foreground event follows (clicking the
      // already-foreground window changes nothing). A bounded wait
      // chain while the same window is still foreground covers that
      // race: each step re-checks the ready token first and only
      // re-activates a target that has not proven ready.
      retryForeground_ = foreground;
      foregroundRetryIndex_ = 0;
      SetTimer(hwndHost_, kForegroundRetryTimerId, kForegroundRetryDelaysMs[0], nullptr);
    }
    if (pendingForeground_ && pendingForeground_ != foreground) {
      const HWND pending = pendingForeground_;
      pendingForeground_ = nullptr;
      OnForegroundChanged(pending);
    } else {
      pendingForeground_ = nullptr;
    }
    if (activationResult != S_OK) {
      // Allow a later foreground event for this same window to retry.
      lastForeground_ = nullptr;
      OutputDebugStringW(L"Suborno: failed to activate the TSF profile for the "
                         L"foreground app.\n");
    }
  }

  static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppHost *self = nullptr;
    if (msg == WM_NCCREATE) {
      auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
      self = static_cast<AppHost *>(cs->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
      self = reinterpret_cast<AppHost *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self)
      return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (self->wmSettingsChanged_ != 0 && msg == self->wmSettingsChanged_) {
      if (self->suppressSelfSettingsNotify_) {
        return 0;
      }
      self->settings_ = SettingsStore::Load();
      // Mode/layout may have changed (e.g. Ctrl+Alt+B in another app): let
      // the next foreground change reactivate even for a known window.
      self->lastForeground_ = nullptr;
      self->BroadcastRefreshToWindows();
      // No foreground event follows a settings change in the already
      // foreground window (CI #1204: Layout Editor deactivated after
      // rule update, watcher never re-ran). Reactivate the current
      // foreground window; mode-off is checked inside.
      if (HWND foreground = GetForegroundWindow()) {
        self->OnForegroundChanged(foreground, ActivationReason::Retry);
      }
      return 0;
    }

    if (msg == WM_FOREGROUND_CHANGED) {
      HWND target = reinterpret_cast<HWND>(wParam);
      if (lParam == 1) {
        // Focus event: only Explorer/SearchApp edit focus re-activates.
        DWORD pid = 0;
        GetWindowThreadProcessId(target, &pid);
        // Focus events fire system-wide for every click; resolving the
        // process image each time costs OpenProcess + query on the host
        // UI thread. Cache the last PID's verdict briefly (focus bursts
        // share a PID; the short TTL bounds PID-reuse staleness).
        const ULONGLONG focusNow = GetTickCount64();
        bool isExplorerOrSearch = false;
        if (pid != 0 && pid == self->focusImageCachePid_ &&
            focusNow - self->focusImageCacheTick_ < 2000) {
          isExplorerOrSearch = self->focusImageCacheIsExplorer_;
        } else {
          HANDLE proc = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
          std::array<wchar_t, MAX_PATH> image{};
          DWORD size = static_cast<DWORD>(image.size());
          const bool ok = proc && QueryFullProcessImageNameW(proc, 0, image.data(), &size);
          if (proc)
            CloseHandle(proc);
          const std::wstring_view name =
              ok ? std::wstring_view(image.data(), size) : std::wstring_view{};
          const auto slash = name.find_last_of(L'\\');
          const std::wstring_view base =
              slash == std::wstring_view::npos ? name : name.substr(slash + 1);
          isExplorerOrSearch = base == L"explorer.exe" || base == L"SearchApp.exe";
          self->focusImageCachePid_ = pid;
          self->focusImageCacheIsExplorer_ = isExplorerOrSearch;
          self->focusImageCacheTick_ = focusNow;
        }
        if (!isExplorerOrSearch)
          return 0;
        if (HWND root = GetAncestor(target, GA_ROOT))
          target = root;
        self->OnForegroundChanged(target, ActivationReason::Focus);
        return 0;
      }
      self->OnForegroundChanged(target);
      return 0;
    }
    if (msg == WM_UPDATE_CHECKED) {
      auto *info = reinterpret_cast<suborno::engine::UpdateInfo *>(lParam);
      if (info) {
        info->currentVersion = self->updateInfo_.currentVersion;
        self->updateInfo_ = *info;
        delete info;
        self->MaybeShowUpdateBalloon();
        self->BroadcastRefreshToWindows();
      }
      return 0;
    }
    if (msg == WM_TIMER && wParam == kUpdateCheckTimerId) {
      self->StartUpdateCheckAsync();
      return 0;
    }
    if (msg == WM_TIMER && wParam == kDeliberateEnglishTimerId) {
      self->CheckDeliberateEnglishChoice();
      return 0;
    }
    if (msg == WM_TIMER && wParam == kFocusDebounceTimerId) {
      KillTimer(hwnd, kFocusDebounceTimerId);
      self->focusDebounceTimerArmed_ = false;
      const HWND focusTarget = self->pendingFocusForeground_;
      self->pendingFocusForeground_ = nullptr;
      // Trailing edge of a focus burst: activate only if the user is
      // still in that window; if they already moved on, the new
      // foreground app's own event owns activation and a stale
      // session activation must not fire behind it. Mode-off/English
      // is re-checked inside OnForegroundChanged.
      if (focusTarget && IsWindow(focusTarget) && focusTarget == GetForegroundWindow()) {
        self->OnForegroundChanged(focusTarget, ActivationReason::FocusTrailing);
      } else if (focusTarget) {
        TraceWatcher(L"focus-trailing-dropped", focusTarget, S_FALSE);
      }
      return 0;
    }
    if (msg == WM_TIMER && wParam == kForegroundRetryTimerId) {
      KillTimer(hwnd, kForegroundRetryTimerId);
      const HWND retry = self->retryForeground_;
      if (retry && retry == GetForegroundWindow() && TargetThreadIsReady(retry)) {
        // Bounded wait satisfied: target ActivateEx finished and
        // published its token. Stop without another activation.
        TraceWatcher(L"target-ready-wait", retry, S_OK);
      } else if (retry && retry == GetForegroundWindow()) {
        self->OnForegroundChanged(retry, ActivationReason::Retry);
        // Continue the bounded chain only while Bangla mode is still
        // on (OnForegroundChanged reloads persisted mode) and the
        // same window is still foreground.
        ++self->foregroundRetryIndex_;
        if (self->settings_.imeEnabled &&
            self->foregroundRetryIndex_ < std::size(kForegroundRetryDelaysMs) &&
            retry == GetForegroundWindow()) {
          SetTimer(hwnd, kForegroundRetryTimerId,
                   kForegroundRetryDelaysMs[self->foregroundRetryIndex_], nullptr);
          return 0;
        }
      }
      self->retryForeground_ = nullptr;
      self->foregroundRetryIndex_ = 0;
      return 0;
    }

    switch (msg) {
    case WM_HOTKEY:
      if (wParam == kToggleHotkeyId) {
        self->ToggleImeEnabled();
      }
      return 0;
    case WM_TRAY_ICON:
      if (lParam == NIN_BALLOONUSERCLICK) {
        self->ShowSettings();
      } else if (lParam == WM_LBUTTONUP) {
        self->ShowTopbarNow();
        self->PersistAndSync();
      } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
        self->ShowTrayMenu();
      }
      return 0;
    case WM_COMMAND:
      if (LOWORD(wParam) == IDM_TRAY_OPEN) {
        // Existing-host double-click: paint the bar before the save
        // and before Settings opens, never after them.
        self->ShowTopbarNow();
        self->PersistAndSync();
        self->ShowSettings();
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

  static AppHost *s_instance_;

  HINSTANCE hInst_ = nullptr;
  HWND hwndHost_ = nullptr;
  HWINEVENTHOOK foregroundHook_ = nullptr;
  HWINEVENTHOOK focusHook_ = nullptr;
  HWND lastForeground_ = nullptr;
  HWND pendingFocusForeground_ = nullptr;
  bool focusDebounceTimerArmed_ = false;
  ULONGLONG lastFocusActivationTick_ = 0;
  HWND pendingForeground_ = nullptr;
  HWND retryForeground_ = nullptr;
  std::size_t foregroundRetryIndex_ = 0;
  ULONGLONG lastForegroundActivationTick_ = 0;
  bool reactivatingForeground_ = false;
  // SendNotifyMessageW(HWND_BROADCAST) also delivers synchronously to
  // this host window. For host-initiated layout/toggle changes the host
  // has already updated settings_, repainted its windows and runs the
  // explicit TSF activation itself, so the self-delivery only repeated
  // a full settings Load + BroadcastRefresh + foreground activation
  // (one Top Bar click activated the profile 3-4 times: self-notify,
  // explicit, watcher, retry). Suppress only that self-delivery;
  // external notifications (TSF toggle, Layout Editor) still run the
  // full handler, including its foreground reactivation.
  bool suppressSelfSettingsNotify_ = false;
  DWORD focusImageCachePid_ = 0;
  bool focusImageCacheIsExplorer_ = false;
  ULONGLONG focusImageCacheTick_ = 0;
  std::wstring lastTrayTip_;
  NOTIFYICONDATAW nid_{};
  UINT wmSettingsChanged_ = 0;
  SettingsState settings_;
  SettingsState lastPersistedSettings_;
  suborno::engine::UpdateInfo updateInfo_;
  std::int64_t updateSnoozedUntil_ = 0;

  std::unique_ptr<suborno::app::TopbarWindow> topbar_;
  std::unique_ptr<suborno::app::SettingsWindow> settingsWin_;
  std::unique_ptr<suborno::app::OskWindow> oskWin_;
  std::unique_ptr<suborno::app::LayoutEditorWindow> layoutWin_;
  std::unique_ptr<suborno::app::SyncTypeWindow> syncTypeWin_;
  std::unique_ptr<suborno::app::AboutWindow> aboutWin_;
  std::unique_ptr<suborno::app::WelcomeWindow> welcomeWin_;
};

AppHost *AppHost::s_instance_ = nullptr;

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrev*/, PWSTR lpCmdLine, int /*nCmdShow*/) {
  const std::wstring cmdLine = lpCmdLine ? lpCmdLine : L"";

  if (cmdLine == L"--quit") {
    return RequestApplicationShutdown();
  }

  // Explorer double-click on a .sbd file (file association): verify
  // and describe it, never execute or edit it. Identification is by
  // magic header/version/checksum inside the loader, so a foreign
  // .sbd (Thunderbird/SeqBuilder/Superbase) is reported as not a
  // Suborno dictionary instead of being opened as one.
  constexpr std::wstring_view kVerifyPrefix = L"--verify-dictionary ";
  if (cmdLine.starts_with(kVerifyPrefix)) {
    std::wstring path = cmdLine.substr(kVerifyPrefix.size());
    if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"') {
      path = path.substr(1, path.size() - 2);
    }
    suborno::engine::AutoCorrectDictionary dictionary;
    if (dictionary.LoadFromFile(suborno::app::draw::WideToUtf8(path))) {
      const std::wstring message = L"This is a valid Suborno Binary Dictionary (.sbd).\n\nRules: " +
                                   std::to_wstring(dictionary.Size()) +
                                   L"\n\nIt is compiled data used by Suborno while typing; "
                                   L"there is nothing to edit here. To change rules, open "
                                   L"Suborno Settings / Layout Editor.";
      MessageBoxW(nullptr, message.c_str(), L"Suborno Binary Dictionary",
                  MB_OK | MB_ICONINFORMATION);
      return 0;
    }
    MessageBoxW(nullptr,
                L"This file is not a valid Suborno Binary Dictionary.\n\n"
                L"It may be corrupt, or a .sbd file from another program "
                L"(the extension is shared). Suborno has not changed it.",
                L"Suborno Binary Dictionary", MB_OK | MB_ICONWARNING);
    return 1;
  }

  if (cmdLine == L"--provision-input") {
    // Installer provisioning, run by Inno Setup with runasoriginaluser
    // even for silent installs (no skipifsilent/postinstall barrier):
    // in the original user's context, enable the profile, always
    // InstallLayoutOrTip + SetDefaultLayoutOrTip, switch the current
    // language to 0x0845 and ActivateProfile-verify, then exit. This
    // must never run elevated (HKCU/input configuration would land on
    // the admin account) and never starts the Top Bar host.
    const HRESULT provisionResult = suborno::tsf::ProvisionSubornoForInstall();
    // Persist the exact HRESULT beside DefaultTipLastResult so an
    // installer/CI failure is diagnosable from one registry query
    // instead of a bare exit code 1 (OutputDebugString is invisible
    // to the silent installer).
    const DWORD provisionHr = static_cast<DWORD>(provisionResult);
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"ProvisionInputLastHr", REG_DWORD,
                    &provisionHr, sizeof(provisionHr));
    // Indicator last, in the original user's context: the elevated
    // installer's ApplyHiddenLanguageIndicator lands on the admin
    // account, and the InstallLayoutOrTip / language change above can
    // switch this user's session back to the legacy desktop bar
    // (CI run 51570116421: SPI_GETSYSTEMLANGUAGEBAR=True after
    // install). Re-assert the hidden state after provisioning.
    // Persist the loaded settings first: on a fresh install no
    // SettingsRevision exists yet, so Save writes every field,
    // including HideLanguageIndicator=1 (the hidden-by-default
    // choice). Apply alone left that value absent from the registry,
    // so the installed state could not be read back or distinguished
    // from "never configured". Save(Load()) is a write-skip when a
    // stable revision already matches (upgrade with a saved choice),
    // and the force apply below still re-asserts the live state.
    const SettingsState provisionSettings = SettingsStore::Load();
    if (!SettingsStore::Save(provisionSettings)) {
      OutputDebugStringW(L"Suborno: could not persist settings at --provision-input.\n");
    }
    ApplyIndicatorForSettings(provisionSettings);
    std::array<wchar_t, 192> message{};
    _snwprintf_s(message.data(), message.size(), _TRUNCATE,
                 L"Suborno P0DIAG --provision-input hr=0x%08lX pid=%lu tid=%lu\n",
                 static_cast<unsigned long>(provisionResult),
                 static_cast<unsigned long>(GetCurrentProcessId()),
                 static_cast<unsigned long>(GetCurrentThreadId()));
    OutputDebugStringW(message.data());
    return SUCCEEDED(provisionResult) ? 0 : 1;
  }

  if (cmdLine == L"--activate-suborno-whole-desktop") {
    // Explicit global recovery command: activates Suborno on every thread
    // of the current desktop and may replace other applications' active
    // input method. Never invoked by layout selection, mode switching,
    // startup, or foreground handling.
    return SUCCEEDED(suborno::tsf::ActivateSubornoForWholeDesktopExplicitly()) ? 0 : 1;
  }

  HANDLE hMutex = CreateMutexW(nullptr, TRUE, SUBORNO_SINGLE_MUTEX);
  if (!hMutex)
    return 1;
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND existing = FindWindowW(kTrayClassName, nullptr);
    if (existing) {
      PostMessageW(existing, WM_COMMAND, IDM_TRAY_OPEN, 0);
    }
    CloseHandle(hMutex);
    return 0;
  }

  const HRESULT comInitializationResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(comInitializationResult)) {
    MessageBoxW(nullptr,
                L"Suborno could not initialize its Windows Text Services COM "
                L"apartment.",
                L"Suborno", MB_OK | MB_ICONERROR);
    CloseHandle(hMutex);
    return 1;
  }

  INITCOMMONCONTROLSEX icc{.dwSize = sizeof(INITCOMMONCONTROLSEX),
                           .dwICC = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
  InitCommonControlsEx(&icc);

  AppHost host(hInstance);
  if (!host.Create()) {
    CoUninitialize();
    CloseHandle(hMutex);
    return 1;
  }
  host.ApplyStartupCommand(cmdLine);

  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  host.Shutdown();
  CoUninitialize();
  CloseHandle(hMutex);
  return static_cast<int>(msg.wParam);
}
