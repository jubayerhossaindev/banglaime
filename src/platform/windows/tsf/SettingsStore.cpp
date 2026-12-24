// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SettingsStore.h"
#include "Define.h"
#include "Globals.h"
#include "RegKey.h"
#include "SettingsTransaction.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <shlobj.h>
#include <sstream>
#include <utility>
#include <variant>
#include <vector>

namespace suborno::tsf {

using namespace suborno::engine;

namespace {

std::vector<LayoutId> ParseEnabledLayouts(const std::wstring &csv) {
  std::vector<LayoutId> out;
  std::wstringstream ss(csv);
  std::wstring item;
  while (std::getline(ss, item, L',')) {
    if (item.empty())
      continue;
    try {
      const unsigned long val = std::stoul(item);
      switch (val) {
      case 1:
        out.push_back(LayoutId::BornoPhonetic);
        break;
      case 2:
        out.push_back(LayoutId::Khipro);
        break;
      case 3:
        out.push_back(LayoutId::AvroPhonetic);
        break;
      case 5:
        out.push_back(LayoutId::National);
        break;
      case 6:
        out.push_back(LayoutId::Probhat);
        break;
      default:
        break;
      }
    } catch (...) {
    }
  }
  if (out.empty()) {
    out.push_back(LayoutId::BornoPhonetic);
  }
  return out;
}

std::wstring FormatEnabledLayouts(const std::vector<LayoutId> &layouts) {
  std::wstring out;
  for (size_t i = 0; i < layouts.size(); ++i) {
    if (i > 0)
      out += L",";
    out += std::to_wstring(static_cast<uint32_t>(layouts[i]));
  }
  if (out.empty())
    out = L"1";
  return out;
}

std::wstring GetUserSubornoDir() {
  wchar_t appData[MAX_PATH] = {};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
    std::wstring dir = std::wstring(appData) + L"\\Suborno";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
  }
  return L"";
}

// One registry value written by SettingsStore::Save, plus the raw snapshot
// used to roll it back. The snapshot keeps the original type and bytes so
// rollback restores exactly what was there before, even if a value was
// persisted with an unexpected type.
struct SettingsEntry {
  const wchar_t *name = nullptr;
  std::variant<DWORD, std::wstring> value;
};

struct RegistryValueSnapshot {
  DWORD type = REG_NONE;
  std::vector<BYTE> bytes;
};

bool SnapshotRegistryValue(HKEY key, const SettingsEntry &entry,
                           std::optional<RegistryValueSnapshot> &out) {
  DWORD type = REG_NONE;
  DWORD bytes = 0;
  LONG result = RegQueryValueExW(key, entry.name, nullptr, &type, nullptr, &bytes);
  if (result == ERROR_FILE_NOT_FOUND) {
    out = std::nullopt;
    return true;
  }
  if (result != ERROR_SUCCESS) {
    return false;
  }
  RegistryValueSnapshot snapshot;
  snapshot.type = type;
  snapshot.bytes.resize(bytes);
  if (bytes > 0) {
    result =
        RegQueryValueExW(key, entry.name, nullptr, &snapshot.type, snapshot.bytes.data(), &bytes);
    if (result != ERROR_SUCCESS) {
      return false;
    }
    snapshot.bytes.resize(bytes);
  }
  out = std::move(snapshot);
  return true;
}

bool RestoreRegistryValue(HKEY key, const SettingsEntry &entry,
                          const std::optional<RegistryValueSnapshot> &snapshot) {
  if (!snapshot.has_value()) {
    const LONG result = RegDeleteValueW(key, entry.name);
    return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
  }
  const BYTE *data = snapshot->bytes.empty() ? nullptr : snapshot->bytes.data();
  return RegSetValueExW(key, entry.name, 0, snapshot->type, data,
                        static_cast<DWORD>(snapshot->bytes.size())) == ERROR_SUCCESS;
}

// Windows language indicator (the ENG switcher in the taskbar).
//
// There is no single "hide the indicator" switch. While hiding is
// active the legacy desktop language bar is forced OFF
// (SPI_SETSYSTEMLANGUAGEBAR with FALSE, the "Use the desktop language
// bar when it's available" setting) and
// HKCU\Software\Microsoft\CTF\LangBar\ShowStatus = 3 (0 = floating on
// desktop, 4 = docked in the taskbar, 3 = hidden). The saved previous
// legacy-bar value is restored only when hiding is turned off in
// Settings or on uninstall, never while hiding is active: restoring a
// saved TRUE here re-enabled the desktop bar on a real PC, where it
// stayed visible on top of the desktop next to the taskbar indicator.
// Per Microsoft, SPI_SETSYSTEMLANGUAGEBAR has no effect on the modern
// Input Switcher, so turning the legacy bar on never removed ENG; it
// only added the second, desktop surface. These are separate surfaces:
// ShowStatus and ITfLangBarMgr::ShowFloating(TF_SFT_HIDDEN) govern the
// legacy/floating language bar, and no Microsoft API guarantees that
// the Windows 10/11 taskbar Input Indicator (ENG) disappears.
// Registry/SPI state is therefore not proof by itself; the actual
// taskbar must be checked in screenshot evidence on real Windows. Both previous values are saved
// first, under HKCU\Software\Suborno, so the choice can be undone exactly:
//   PreviousLangBarShowStatus          previous ShowStatus value
//   PreviousLangBarShowStatusExisted   1/0; its presence is the marker
//                                      that a previous state was saved
//   PreviousLegacyLanguageBarEnabled   previous SPI_GETSYSTEMLANGUAGEBAR
// The installer writes the same values when it hides the indicator at
// install time and reads them back to restore on uninstall.
constexpr wchar_t kLangBarRegKey[] = L"Software\\Microsoft\\CTF\\LangBar";
constexpr DWORD kLangBarShowStatusHidden = 3;

// Best-effort live update of the desktop language bar through
// ITfLangBarMgr::ShowFloating, so a floating/docked bar disappears (or
// reappears) immediately instead of at the next sign-in. TF_CreateLangBarMgr
// is resolved dynamically: no target links msctf.lib, and failure here
// must never fail the setting itself, because the registry + SPI state
// above is what Windows reads at sign-in.
void NotifyLangBarVisibility(DWORD showFloatingFlags) {
  // Full System32 path: never resolve a system DLL through the search
  // order, which can pick a same-named DLL planted beside the executable.
  wchar_t systemDirectory[MAX_PATH] = {};
  const UINT length = GetSystemDirectoryW(systemDirectory, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) {
    return;
  }
  const std::wstring msctfPath = std::wstring(systemDirectory, length) + L"\\msctf.dll";
  HMODULE msctf = LoadLibraryExW(msctfPath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (msctf == nullptr) {
    return;
  }
  using CreateLangBarMgrFn = HRESULT(WINAPI *)(ITfLangBarMgr **);
  const auto createLangBarMgr =
      reinterpret_cast<CreateLangBarMgrFn>(GetProcAddress(msctf, "TF_CreateLangBarMgr"));
  if (createLangBarMgr != nullptr) {
    ITfLangBarMgr *langBarMgr = nullptr;
    if (SUCCEEDED(createLangBarMgr(&langBarMgr)) && langBarMgr != nullptr) {
      langBarMgr->ShowFloating(showFloatingFlags);
      langBarMgr->Release();
    }
  }
  FreeLibrary(msctf);
}

bool SetLegacyLanguageBarEnabled(bool enabled) {
  // Microsoft: "Set pvParam to TRUE/FALSE" for SPI_SETSYSTEMLANGUAGEBAR,
  // like SPI_SETTHREADLOCALINPUTSETTINGS the BOOL travels cast to PVOID,
  // NOT as a pointer. Passing &value (a nonzero address) enabled the
  // legacy bar even when disabling: CI probe SPI_SET(0) read back True.
  return SystemParametersInfoW(
             SPI_SETSYSTEMLANGUAGEBAR, 0,
             reinterpret_cast<PVOID>(static_cast<uintptr_t>(enabled ? TRUE : FALSE)),
             SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}

} // namespace

SettingsState SettingsStore::Load() {
  SettingsState st;
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) != ERROR_SUCCESS) {
    return st;
  }

  auto readBool = [&](const wchar_t *name, bool &target) {
    DWORD dw = 0;
    if (key.QueryDword(name, dw) == ERROR_SUCCESS) {
      target = (dw != 0);
    }
  };
  auto readInt = [&](const wchar_t *name, int32_t &target) {
    DWORD dw = 0;
    if (key.QueryDword(name, dw) == ERROR_SUCCESS) {
      target = static_cast<int32_t>(dw);
    }
  };

  readBool(L"PhoneticCorrection", st.phoneticAutoCorrect);
  readBool(L"ImeEnabled", st.imeEnabled);

  DWORD dw = 0;
  if (key.QueryDword(L"TypingStyle", dw) == ERROR_SUCCESS) {
    st.typingStyle = (dw == 1) ? TypingStyle::Traditional : TypingStyle::Normal;
  }
  if (key.QueryDword(L"CurrentLayout", dw) == ERROR_SUCCESS) {
    switch (dw) {
    case 1:
      st.currentLayout = LayoutId::BornoPhonetic;
      break;
    case 2:
      st.currentLayout = LayoutId::Khipro;
      break;
    case 3:
      st.currentLayout = LayoutId::AvroPhonetic;
      break;
    case 5:
      st.currentLayout = LayoutId::National;
      break;
    case 6:
      st.currentLayout = LayoutId::Probhat;
      break;
    default:
      break;
    }
  }
  std::wstring enabledCsv;
  if (key.QueryString(L"EnabledLayouts", enabledCsv) == ERROR_SUCCESS && !enabledCsv.empty()) {
    st.enabledLayouts = ParseEnabledLayouts(enabledCsv);
  }

  // General tab
  readBool(L"RememberLastLayout", st.rememberLastLayout);
  readBool(L"HideLanguageIndicator", st.hideLanguageIndicator);
  if (key.QueryDword(L"StartAs", dw) == ERROR_SUCCESS && dw <= 2U) {
    st.startAs = static_cast<StartAsMode>(dw);
  }
  if (key.QueryDword(L"SwitchingMode", dw) == ERROR_SUCCESS && dw <= 1U) {
    st.switchingMode = static_cast<SwitchingMode>(dw);
  }

  // Interface tab
  if (key.QueryDword(L"Theme", dw) == ERROR_SUCCESS && dw <= 9U) {
    st.theme = static_cast<ThemeId>(dw);
  }
  readBool(L"ShowCandidateWindow", st.showCandidateWindow);
  readBool(L"NextWordPrediction", st.nextWordPrediction);
  readBool(L"SuggestionCandidates", st.suggestionCandidates);
  if (key.QueryDword(L"Orientation", dw) == ERROR_SUCCESS && dw <= 1U) {
    st.orientation = static_cast<CandidateOrientation>(dw);
  }
  readBool(L"FixedHeight", st.fixedHeight);
  readBool(L"UseOsDefaultBanglaFont", st.useOsDefaultBanglaFont);
  readBool(L"EnableSlidingEffect", st.enableSlidingEffect);
  readBool(L"FollowMousePointer", st.followMousePointer);
  readBool(L"RememberTopbarPosition", st.rememberTopbarPosition);

  // Topbar tab
  readBool(L"TopbarVisible", st.topbarVisible);
  readInt(L"TopbarX", st.topbarX);
  readInt(L"TopbarY", st.topbarY);
  readBool(L"EnableIdleDimming", st.enableIdleDimming);
  readInt(L"IdleOpacityPercent", st.idleOpacityPercent);
  readInt(L"IdleTimeSeconds", st.idleTimeSeconds);

  // Input tab
  if (key.QueryDword(L"LayoutShortcut", dw) == ERROR_SUCCESS && dw <= 9U) {
    st.layoutShortcut = static_cast<LayoutShortcut>(dw);
  }
  readBool(L"DisableEncodingShortcut", st.disableEncodingShortcut);
  readBool(L"MapNumpadToBanglaNumbers", st.mapNumpadToBanglaNumbers);
  readBool(L"ChangeLocaleToBnBD", st.changeLocaleToBnBD);
  readBool(L"IgnoreCapsLock", st.ignoreCapsLock);
  readBool(L"SelectCandidateWithNumbers", st.selectCandidateWithNumbers);

  ClampSettings(st);
  return st;
}

bool SettingsStore::Save(const SettingsState &stateIn) {
  SettingsState state = stateIn;
  ClampSettings(state);

  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }

  // Every value is written as one transaction: the previous values are
  // captured first and restored on any failure, so a save that fails
  // part-way never leaves a mix of old and new settings behind (BUG-027).
  DWORD currentRevision = 0;
  key.QueryDword(L"SettingsRevision", currentRevision);
  const DWORD nextRevision = currentRevision == 0xFFFFFFFFu ? 1u : currentRevision + 1u;
  const std::vector<SettingsEntry> entries = {
      {.name = L"PhoneticCorrection", .value = state.phoneticAutoCorrect ? 1u : 0u},
      {.name = L"TypingStyle", .value = static_cast<DWORD>(state.typingStyle)},
      {.name = L"ImeEnabled", .value = state.imeEnabled ? 1u : 0u},
      {.name = L"CurrentLayout", .value = static_cast<DWORD>(state.currentLayout)},
      {.name = L"EnabledLayouts", .value = FormatEnabledLayouts(state.enabledLayouts)},

      // General tab
      {.name = L"RememberLastLayout", .value = state.rememberLastLayout ? 1u : 0u},
      {.name = L"HideLanguageIndicator", .value = state.hideLanguageIndicator ? 1u : 0u},
      {.name = L"StartAs", .value = static_cast<DWORD>(state.startAs)},
      {.name = L"SwitchingMode", .value = static_cast<DWORD>(state.switchingMode)},

      // Interface tab
      {.name = L"Theme", .value = static_cast<DWORD>(state.theme)},
      {.name = L"ShowCandidateWindow", .value = state.showCandidateWindow ? 1u : 0u},
      {.name = L"NextWordPrediction", .value = state.nextWordPrediction ? 1u : 0u},
      {.name = L"SuggestionCandidates", .value = state.suggestionCandidates ? 1u : 0u},
      {.name = L"Orientation", .value = static_cast<DWORD>(state.orientation)},
      {.name = L"FixedHeight", .value = state.fixedHeight ? 1u : 0u},
      {.name = L"UseOsDefaultBanglaFont", .value = state.useOsDefaultBanglaFont ? 1u : 0u},
      {.name = L"EnableSlidingEffect", .value = state.enableSlidingEffect ? 1u : 0u},
      {.name = L"FollowMousePointer", .value = state.followMousePointer ? 1u : 0u},
      {.name = L"RememberTopbarPosition", .value = state.rememberTopbarPosition ? 1u : 0u},

      // Topbar tab
      {.name = L"TopbarVisible", .value = state.topbarVisible ? 1u : 0u},
      {.name = L"TopbarX", .value = static_cast<DWORD>(state.topbarX)},
      {.name = L"TopbarY", .value = static_cast<DWORD>(state.topbarY)},
      {.name = L"EnableIdleDimming", .value = state.enableIdleDimming ? 1u : 0u},
      {.name = L"IdleOpacityPercent", .value = static_cast<DWORD>(state.idleOpacityPercent)},
      {.name = L"IdleTimeSeconds", .value = static_cast<DWORD>(state.idleTimeSeconds)},

      // Input tab
      {.name = L"LayoutShortcut", .value = static_cast<DWORD>(state.layoutShortcut)},
      {.name = L"DisableEncodingShortcut", .value = state.disableEncodingShortcut ? 1u : 0u},
      {.name = L"MapNumpadToBanglaNumbers", .value = state.mapNumpadToBanglaNumbers ? 1u : 0u},
      {.name = L"ChangeLocaleToBnBD", .value = state.changeLocaleToBnBD ? 1u : 0u},
      {.name = L"IgnoreCapsLock", .value = state.ignoreCapsLock ? 1u : 0u},
      {.name = L"SelectCandidateWithNumbers", .value = state.selectCandidateWithNumbers ? 1u : 0u},
      // Publish last: a reader must not cache a new revision with the old mode/layout.
      {.name = L"SettingsRevision", .value = nextRevision},
  };

  if (!ApplySettingsTransaction<SettingsEntry, RegistryValueSnapshot>(
          entries,
          [&key](const SettingsEntry &entry, std::optional<RegistryValueSnapshot> &out) {
            return SnapshotRegistryValue(key.Get(), entry, out);
          },
          [&key](const SettingsEntry &entry) {
            if (const auto *dword = std::get_if<DWORD>(&entry.value)) {
              return key.SetDword(entry.name, *dword) == ERROR_SUCCESS;
            }
            return key.SetString(entry.name, std::get<std::wstring>(entry.value)) == ERROR_SUCCESS;
          },
          [&key](const SettingsEntry &entry, const std::optional<RegistryValueSnapshot> &snapshot) {
            return RestoreRegistryValue(key.Get(), entry, snapshot);
          })) {
    return false;
  }

  // Applied here, inside Save, so every caller (Settings window, TSF
  // toggles, startup) gets the Windows indicator state that matches the
  // persisted choice without extra wiring. The apply is a no-op when
  // Windows already matches, so frequent saves stay cheap. Reporting
  // failure lets callers roll back to the previous settings, which
  // re-applies the previous indicator state.
  return ApplyLanguageIndicatorSetting(state.hideLanguageIndicator);
}

bool SettingsStore::ApplyLanguageIndicatorSetting(bool hide, bool force) {
  RegKey subornoKey;
  if (subornoKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) !=
      ERROR_SUCCESS) {
    return false;
  }
  DWORD previousShowStatusExisted = 0;
  const bool hasSavedPrevious = subornoKey.QueryDword(L"PreviousLangBarShowStatusExisted",
                                                      previousShowStatusExisted) == ERROR_SUCCESS;

  if (hide) {
    RegKey langBarKey;
    if (langBarKey.Create(HKEY_CURRENT_USER, kLangBarRegKey, KEY_READ | KEY_WRITE) !=
        ERROR_SUCCESS) {
      return false;
    }
    DWORD currentShowStatus = 0;
    const bool currentShowStatusExisted =
        langBarKey.QueryDword(L"ShowStatus", currentShowStatus) == ERROR_SUCCESS;
    BOOL legacyEnabled = FALSE;
    if (SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, &legacyEnabled, 0) == FALSE) {
      return false;
    }

    if (!hasSavedPrevious) {
      // Save the pre-Suborno Windows state before touching it. The
      // Existed flag is written last: its presence marks a complete
      // saved state, and it is never overwritten afterwards, so repeat
      // applies (and upgrades) keep the original values. This also runs
      // when Windows is already hidden, so undoing restores the user's
      // own hidden state instead of forcing the indicator back on.
      if (subornoKey.SetDword(L"PreviousLangBarShowStatus",
                              currentShowStatusExisted ? currentShowStatus : 0) != ERROR_SUCCESS ||
          subornoKey.SetDword(L"PreviousLegacyLanguageBarEnabled", legacyEnabled ? 1u : 0u) !=
              ERROR_SUCCESS ||
          subornoKey.SetDword(L"PreviousLangBarShowStatusExisted",
                              currentShowStatusExisted ? 1u : 0u) != ERROR_SUCCESS) {
        return false;
      }
    }

    // ShowStatus first, then the legacy bar off, so the desktop
    // language bar never flashes visible while it is being removed.
    if (!currentShowStatusExisted || currentShowStatus != kLangBarShowStatusHidden) {
      if (langBarKey.SetDword(L"ShowStatus", kLangBarShowStatusHidden) != ERROR_SUCCESS) {
        return false;
      }
    }
    // While hiding is active the legacy bar is unconditionally OFF.
    // The saved previous value must not be restored here: on a real PC
    // PreviousLegacyLanguageBarEnabled=1 made every startup/layout
    // save re-enable the desktop bar, which stayed visible on top of
    // the desktop. It is restored only by the show path below (Settings
    // hide-off) and by the uninstaller.
    // Already hidden and the legacy bar already off: skip the
    // SPIF_SENDCHANGE broadcast + lang-bar notify. Save() runs on every
    // layout switch, and re-asserting unchanged Windows state there was
    // pure latency. Startup passes force=true for the shell-lag case.
    if (!force && currentShowStatusExisted && currentShowStatus == kLangBarShowStatusHidden &&
        legacyEnabled == FALSE) {
      return true;
    }
    // Notify first, SPI off LAST: CI (run 51570116421) proved the live
    // state ended ON after install + host startup even though both the
    // installer and this apply set it OFF. ShowFloating(TF_SFT_HIDDEN)
    // and the profile/language provisioning that follows install can
    // switch Windows back to the legacy desktop bar, so the final
    // operation here must be the SPI_SET(FALSE), verified by readback.
    NotifyLangBarVisibility(TF_SFT_HIDDEN);
    if (!SetLegacyLanguageBarEnabled(false)) {
      return false;
    }
    BOOL legacyAfter = FALSE;
    if (SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, &legacyAfter, 0) != FALSE &&
        legacyAfter != FALSE) {
      OutputDebugStringW(L"Suborno: legacy language bar still ON after SPI_SET(FALSE) readback.\n");
      if (!SetLegacyLanguageBarEnabled(false)) {
        return false;
      }
    }
    return true;
  }

  // Showing again only undoes what hiding saved. With nothing saved,
  // Windows was never changed by Suborno and is left exactly as it is.
  if (!hasSavedPrevious) {
    return true;
  }
  DWORD previousLegacyEnabled = 0;
  const bool hasPreviousLegacy = subornoKey.QueryDword(L"PreviousLegacyLanguageBarEnabled",
                                                       previousLegacyEnabled) == ERROR_SUCCESS;
  DWORD previousShowStatus = 0;
  if (previousShowStatusExisted != 0 &&
      subornoKey.QueryDword(L"PreviousLangBarShowStatus", previousShowStatus) != ERROR_SUCCESS) {
    return false;
  }

  RegKey langBarKey;
  if (langBarKey.Create(HKEY_CURRENT_USER, kLangBarRegKey, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  if (hasPreviousLegacy && !SetLegacyLanguageBarEnabled(previousLegacyEnabled != 0)) {
    return false;
  }
  if (previousShowStatusExisted != 0) {
    if (langBarKey.SetDword(L"ShowStatus", previousShowStatus) != ERROR_SUCCESS) {
      return false;
    }
    if (hasPreviousLegacy && previousLegacyEnabled != 0) {
      // The desktop bar is the visible surface again; refresh it live
      // for the known ShowStatus values.
      switch (previousShowStatus) {
      case 0:
        NotifyLangBarVisibility(TF_SFT_SHOWNORMAL);
        break;
      case kLangBarShowStatusHidden:
        NotifyLangBarVisibility(TF_SFT_HIDDEN);
        break;
      case 4:
        NotifyLangBarVisibility(TF_SFT_DESKBAND);
        break;
      default:
        break;
      }
    }
  } else {
    const LONG deleted = RegDeleteValueW(langBarKey.Get(), L"ShowStatus");
    if (deleted != ERROR_SUCCESS && deleted != ERROR_FILE_NOT_FOUND) {
      return false;
    }
  }

  // Restored: drop the saved state so a later hide captures the
  // then-current Windows state afresh.
  RegDeleteValueW(subornoKey.Get(), L"PreviousLangBarShowStatus");
  RegDeleteValueW(subornoKey.Get(), L"PreviousLegacyLanguageBarEnabled");
  RegDeleteValueW(subornoKey.Get(), L"PreviousLangBarShowStatusExisted");
  return true;
}

bool SettingsStore::SetImeMode(bool enabled) noexcept {
  // Atomic single-field write: persists only ImeEnabled + SettingsRevision
  // under HKCU\Software\Suborno, reading current values first so another
  // process's concurrent changes to other fields are never overwritten
  // by this single-field write (P0-2: single mode writer, not full
  // Load→Save).
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }

  DWORD currentImeEnabled = 0;
  const bool hasCurrent =
      key.QueryDword(L"ImeEnabled", currentImeEnabled) == ERROR_SUCCESS;
  const DWORD enabledDword = enabled ? 1u : 0u;
  if (hasCurrent && currentImeEnabled == enabledDword) {
    return true; // already the desired value; nothing to write
  }

  DWORD currentRevision = 0;
  const bool hasRevision =
      key.QueryDword(L"SettingsRevision", currentRevision) == ERROR_SUCCESS;
  const DWORD nextRevision =
      hasRevision ? (currentRevision == 0xFFFFFFFFu ? 1u : currentRevision + 1u) : 1u;

  const std::vector<SettingsEntry> entries = {
      {.name = L"ImeEnabled", .value = enabledDword},
      {.name = L"SettingsRevision", .value = nextRevision},
  };

  return ApplySettingsTransaction<SettingsEntry, RegistryValueSnapshot>(
      entries,
      [&key](const SettingsEntry &entry, std::optional<RegistryValueSnapshot> &out) {
        return SnapshotRegistryValue(key.Get(), entry, out);
      },
      [&key](const SettingsEntry &entry) {
        if (const auto *dword = std::get_if<DWORD>(&entry.value)) {
          return key.SetDword(entry.name, *dword) == ERROR_SUCCESS;
        }
        return key.SetString(entry.name, std::get<std::wstring>(entry.value)) == ERROR_SUCCESS;
      },
      [&key](const SettingsEntry &entry, const std::optional<RegistryValueSnapshot> &snapshot) {
        return RestoreRegistryValue(key.Get(), entry, snapshot);
      });
}

void SettingsStore::NotifySettingsChanged() {
  // RegisterWindowMessageW is intentionally called outside DllMain/loader lock.
  // Function-local static initialization is thread-safe under C++11 and later.
  static const UINT settingsChangedMessage = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
  if (settingsChangedMessage != 0) {
    SendNotifyMessageW(HWND_BROADCAST, settingsChangedMessage, 0, 0);
  }
}

std::unordered_map<std::string, std::string> SettingsStore::LoadLearntChoices() {
  std::unordered_map<std::string, std::string> out;
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty())
    return out;
  const std::filesystem::path path = std::filesystem::path(dir) / L"learnt_choices.tsv";
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open())
    return out;
  std::string line;
  while (std::getline(in, line)) {
    const size_t tab = line.find('\t');
    if (tab != std::string::npos && tab > 0 && tab + 1 < line.size()) {
      out[line.substr(0, tab)] = line.substr(tab + 1);
    }
  }
  return out;
}

void SettingsStore::SaveLearntChoice(const std::string &rawKeysUtf8,
                                     const std::string &chosenUtf8) {
  if (rawKeysUtf8.empty() || chosenUtf8.empty())
    return;
  auto map = LoadLearntChoices();
  map[rawKeysUtf8] = chosenUtf8;
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty())
    return;
  const std::filesystem::path path = std::filesystem::path(dir) / L"learnt_choices.tsv";
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out.is_open())
    return;
  for (const auto &[k, v] : map) {
    out << k << '\t' << v << '\n';
  }
}

void SettingsStore::RemoveLearntChoice(const std::string &rawKeysUtf8) {
  auto map = LoadLearntChoices();
  if (map.erase(rawKeysUtf8) == 0) {
    return;
  }
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return;
  }
  const std::filesystem::path path = std::filesystem::path(dir) / L"learnt_choices.tsv";
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    return;
  }
  for (const auto &[k, v] : map) {
    out << k << '\t' << v << '\n';
  }
}

void SettingsStore::ClearLearntWords() {
  const std::wstring dir = GetUserSubornoDir();
  if (!dir.empty()) {
    DeleteFileW((dir + L"\\learnt_words.tsv").c_str());
  }
}

void SettingsStore::ClearCandidateChoices() {
  const std::wstring dir = GetUserSubornoDir();
  if (!dir.empty()) {
    DeleteFileW((dir + L"\\learnt_choices.tsv").c_str());
  }
}

} // namespace suborno::tsf
