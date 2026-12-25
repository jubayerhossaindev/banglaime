// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SettingsStore.h"
#include "Define.h"
#include "Globals.h"
#include "RegKey.h"
#include "SettingsTransaction.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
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
    out.push_back(LayoutId::AvroPhonetic);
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
    out = L"3"; // Avro, the offered default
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

constexpr wchar_t kRevisionValueName[] = L"SettingsRevision";
constexpr wchar_t kPendingChoiceValueName[] = L"PendingEnglishChoice";
constexpr wchar_t kPendingChoiceMutexName[] = L"Local\\SubornoIME_PendingEnglishChoice";
// Ready token lives in a subkey: the settings watcher RegNotify on
// Software\Suborno is non-recursive, so publishing on every
// ActivateEx never triggers a settings reload storm in other apps.
constexpr wchar_t kTargetReadyRegKey[] = L"Software\\Suborno\\TargetReady";
constexpr wchar_t kTargetReadyValueName[] = L"TargetReadyToken";
constexpr wchar_t kTargetReadyMutexName[] = L"Local\\SubornoIME_TargetReady";
// Pre-upgrade two-DWORD pending pair. Never honoured on read (it could
// be torn, and by upgrade time any live choice is long stale); write and
// clear delete it so it cannot linger as a second source of truth.
constexpr wchar_t kLegacyPendingPidValueName[] = L"PendingEnglishPid";
constexpr wchar_t kLegacyPendingTickValueName[] = L"PendingEnglishTick";
constexpr wchar_t kWriterMutexName[] = L"Local\\SubornoIME_SettingsStoreWriter";
constexpr wchar_t kLearntChoicesMutexName[] = L"Local\\SubornoIME_LearntChoicesWriter";
// Far longer than a Save holds the mutex; only a stuck writer hits this.
constexpr DWORD kWriterWaitMs = 5000;
// Recent consistent Load/Save snapshots kept per process as merge baselines.
constexpr std::size_t kMaxRememberedSnapshots = 8;

struct SnapshotCache {
  std::mutex mutex;
  std::vector<settings_detail::SettingsSnapshot> snapshots;
};

SnapshotCache &GetSnapshotCache() {
  // Function-local static: initialized on first use, outside DllMain.
  static SnapshotCache cache;
  return cache;
}

void RememberSnapshot(const SettingsState &state, settings_detail::SettingsRevision revision,
                      bool savedByThisProcess = false) {
  SnapshotCache &cache = GetSnapshotCache();
  const std::lock_guard<std::mutex> lock(cache.mutex);
  for (auto it = cache.snapshots.begin(); it != cache.snapshots.end(); ++it) {
    if (settings_detail::SettingsStatesEqual(it->state, state)) {
      // A later Load of the same state must not erase the proof that
      // this process saved it (rollback recognition), and a later Save
      // of a previously loaded state must gain that proof.
      savedByThisProcess = savedByThisProcess || it->savedByThisProcess;
      cache.snapshots.erase(it);
      break;
    }
  }
  cache.snapshots.push_back({state, revision, savedByThisProcess});
  if (cache.snapshots.size() > kMaxRememberedSnapshots) {
    cache.snapshots.erase(cache.snapshots.begin());
  }
}

std::vector<settings_detail::SettingsSnapshot> SnapshotCacheCopy() {
  SnapshotCache &cache = GetSnapshotCache();
  const std::lock_guard<std::mutex> lock(cache.mutex);
  return cache.snapshots;
}

// Missing value = settings written before the revision protocol existed (or
// a fresh install); read as stable revision 0, with `exists` distinguishing
// it from a published 0 so Save knows it still has to publish a revision.
settings_detail::SettingsRevision ReadRevision(const RegKey &key, bool &exists) {
  DWORD revision = 0;
  exists = key.QueryDword(kRevisionValueName, revision) == ERROR_SUCCESS;
  return exists ? revision : 0;
}

// Serializes Save (and the indicator apply) across threads and processes so
// field writes and revision parity cannot interleave. The named mutex is
// per logon session (Local\), matching the per-user registry key. If the
// named mutex cannot be created at all (e.g. a sandboxed host process),
// Save proceeds with only the in-process lock plus the revision protocol
// rather than failing outright.
class WriterLock {
public:
  // Defaults to the settings-registry writer; the learnt-choices store
  // passes its own name + process mutex so the two never block (or
  // deadlock against) each other.
  explicit WriterLock(const wchar_t *mutexName = kWriterMutexName,
                      std::mutex &processMutex = ProcessMutex())
      : processLock_(processMutex) {
    namedMutex_ = CreateMutexW(nullptr, FALSE, mutexName);
    if (namedMutex_ == nullptr) {
      return;
    }
    const DWORD wait = WaitForSingleObject(namedMutex_, kWriterWaitMs);
    // WAIT_ABANDONED means the previous writer died holding the mutex; we
    // own it now and Save's odd-revision handling repairs its partial state.
    namedAcquired_ = (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED);
    timedOut_ = (wait == WAIT_TIMEOUT);
  }

  ~WriterLock() {
    if (namedMutex_ != nullptr) {
      if (namedAcquired_) {
        ReleaseMutex(namedMutex_);
      }
      CloseHandle(namedMutex_);
    }
  }

  WriterLock(const WriterLock &) = delete;
  WriterLock &operator=(const WriterLock &) = delete;

  bool TimedOut() const {
    return timedOut_;
  }

private:
  static std::mutex &ProcessMutex() {
    static std::mutex mutex;
    return mutex;
  }

  std::unique_lock<std::mutex> processLock_;
  HANDLE namedMutex_ = nullptr;
  bool namedAcquired_ = false;
  bool timedOut_ = false;
};

// Process-local half of the pending-choice lock, separate from the
// settings writer mutex so a pending write/clear never queues behind a
// full Save (and vice versa); the named mutex is the cross-process half.
std::mutex &PendingChoiceProcessMutex() {
  static std::mutex mutex;
  return mutex;
}

// One packed pending token from the single REG_BINARY value, or nullopt
// when absent/corrupt/foreign. Caller holds the pending lock for
// write/clear; a plain read needs no lock because the record is one
// registry value, never a pair that can tear.
std::optional<settings_detail::PendingEnglishChoice> ReadPendingChoiceRaw(const RegKey &key) {
  std::vector<unsigned char> bytes;
  if (key.QueryBinary(kPendingChoiceValueName, bytes) != ERROR_SUCCESS ||
      bytes.size() != sizeof(settings_detail::PendingEnglishChoiceWords)) {
    return std::nullopt;
  }
  settings_detail::PendingEnglishChoiceWords words{};
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return settings_detail::UnpackPendingEnglishChoice(words);
}

std::mutex &TargetReadyProcessMutex() {
  static std::mutex mutex;
  return mutex;
}

// One packed ready token from the single REG_BINARY value, or
// nullopt when absent/corrupt/foreign. A plain read needs no lock
// because the record is one registry value, never a torn pair.
std::optional<settings_detail::TargetReadyToken> ReadTargetReadyRaw(const RegKey &key) {
  std::vector<unsigned char> bytes;
  if (key.QueryBinary(kTargetReadyValueName, bytes) != ERROR_SUCCESS ||
      bytes.size() != sizeof(settings_detail::TargetReadyTokenWords)) {
    return std::nullopt;
  }
  settings_detail::TargetReadyTokenWords words{};
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return settings_detail::UnpackTargetReadyToken(words);
}

void DeleteLegacyPendingChoiceValues(const RegKey &key) {
  RegDeleteValueW(key.Get(), kLegacyPendingPidValueName);
  RegDeleteValueW(key.Get(), kLegacyPendingTickValueName);
}

// Reads every persisted SettingsState field once. Callers that need a
// consistent snapshot wrap this in the revision protocol (Load); Save
// calls it under the writer lock, where no other writer can interleave.
SettingsState ReadSettingsState(const RegKey &key) {
  SettingsState st;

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
  if (key.QueryDword(L"Theme", dw) == ERROR_SUCCESS && dw <= kMaxStoredThemeValue) {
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
  if (key.QueryDword(L"DefaultLayout", dw) == ERROR_SUCCESS) {
    switch (dw) {
    case 2:
      st.defaultLayout = LayoutId::Khipro;
      break;
    case 3:
      st.defaultLayout = LayoutId::AvroPhonetic;
      break;
    case 5:
      st.defaultLayout = LayoutId::National;
      break;
    case 6:
      st.defaultLayout = LayoutId::Probhat;
      break;
    default:
      break;
    }
  }
  readInt(L"CandidateCount", st.candidateCount);
  readInt(L"OskSizePercent", st.oskSizePercent);
  readBool(L"LargeText", st.largeText);
  readBool(L"ReduceAnimation", st.reduceAnimation);
  readBool(L"HideTaskbarIndicatorExperimental", st.hideTaskbarIndicatorExperimental);

  ClampSettings(st);
  return st;
}

// Defined below, after Save; the caller must already hold the writer lock.
bool ApplyLanguageIndicatorSettingLocked(bool hide, bool experimental, bool force);

} // namespace

SettingsState SettingsStore::Load() {
  const settings_detail::SettingsLoadResult result = settings_detail::LoadSettingsWithBoundedRetry(
      []() -> std::optional<settings_detail::SettingsReadAttempt> {
        RegKey key;
        if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) != ERROR_SUCCESS) {
          // No settings persisted yet: defaults, nothing to retry.
          return std::nullopt;
        }
        settings_detail::SettingsReadAttempt attempt;
        bool revisionExists = false;
        attempt.revisionBefore = ReadRevision(key, revisionExists);
        attempt.state = ReadSettingsState(key);
        attempt.revisionAfter = ReadRevision(key, revisionExists);
        return attempt;
      },
      []() { Sleep(1); });
  if (result.consistentRevision.has_value()) {
    // Only a proven-consistent snapshot may become a merge baseline; a
    // bounded-fallback snapshot may be torn and must not poison merges.
    RememberSnapshot(result.state, *result.consistentRevision);
  }
  return result.state;
}

bool SettingsStore::WritePendingEnglishChoice(unsigned long processId) {
  if (processId == 0) {
    return false;
  }
  // Generation increment is a read-modify-write: serialize it across
  // processes, and fail rather than write unlocked on lock timeout (an
  // unlocked write could reuse a generation and make a later
  // compare-and-swap clear remove the wrong choice).
  WriterLock pendingLock(kPendingChoiceMutexName, PendingChoiceProcessMutex());
  if (pendingLock.TimedOut()) {
    return false;
  }
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  const auto current = ReadPendingChoiceRaw(key);
  const PendingEnglishChoice choice{.processId = static_cast<std::uint32_t>(processId),
                                    .tickLow = static_cast<std::uint32_t>(GetTickCount64()),
                                    .generation = settings_detail::NextPendingEnglishGeneration(
                                        current.has_value() ? current->generation : 0)};
  const auto words = settings_detail::PackPendingEnglishChoice(choice);
  std::vector<unsigned char> bytes(sizeof(words));
  std::memcpy(bytes.data(), words.data(), bytes.size());
  if (key.SetBinary(kPendingChoiceValueName, bytes) != ERROR_SUCCESS) {
    return false;
  }
  DeleteLegacyPendingChoiceValues(key);
  return true;
}

bool SettingsStore::ReadPendingEnglishChoice(PendingEnglishChoice &choice) {
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) != ERROR_SUCCESS) {
    return false;
  }
  const auto current = ReadPendingChoiceRaw(key);
  if (!current.has_value()) {
    return false;
  }
  choice = *current;
  return true;
}

bool SettingsStore::ClearPendingEnglishChoice(const PendingEnglishChoice &expected) {
  if (!settings_detail::IsValidPendingEnglishChoice(expected)) {
    return false;
  }
  // Compare-and-swap under the pending lock: remove the value only if it
  // is still the exact token the caller resolved. A newer choice that
  // landed after the caller's snapshot survives, and the caller sees
  // false instead of silently erasing it (lost update).
  WriterLock pendingLock(kPendingChoiceMutexName, PendingChoiceProcessMutex());
  if (pendingLock.TimedOut()) {
    return false;
  }
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  const auto current = ReadPendingChoiceRaw(key);
  if (!current.has_value() || !(*current == expected)) {
    return false;
  }
  const LONG result = RegDeleteValueW(key.Get(), kPendingChoiceValueName);
  if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND) {
    return false;
  }
  DeleteLegacyPendingChoiceValues(key);
  return true;
}

bool SettingsStore::PublishTargetReady(unsigned long processId, unsigned long threadId) {
  if (processId == 0 || threadId == 0) {
    return false;
  }
  // Generation increment is a read-modify-write: serialize across
  // processes, fail rather than write unlocked on lock timeout.
  WriterLock readyLock(kTargetReadyMutexName, TargetReadyProcessMutex());
  if (readyLock.TimedOut()) {
    return false;
  }
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, kTargetReadyRegKey, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  const auto current = ReadTargetReadyRaw(key);
  const TargetReadyToken token{.processId = static_cast<std::uint32_t>(processId),
                               .threadId = static_cast<std::uint32_t>(threadId),
                               .tickLow = static_cast<std::uint32_t>(GetTickCount64()),
                               .generation = settings_detail::NextTargetReadyGeneration(
                                   current.has_value() ? current->generation : 0)};
  const auto words = settings_detail::PackTargetReadyToken(token);
  std::vector<unsigned char> bytes(sizeof(words));
  std::memcpy(bytes.data(), words.data(), bytes.size());
  return key.SetBinary(kTargetReadyValueName, bytes) == ERROR_SUCCESS;
}

bool SettingsStore::ReadTargetReady(TargetReadyToken &token) {
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, kTargetReadyRegKey, KEY_READ) != ERROR_SUCCESS) {
    return false;
  }
  const auto current = ReadTargetReadyRaw(key);
  if (!current.has_value()) {
    return false;
  }
  token = *current;
  return true;
}

bool SettingsStore::ClearTargetReadyIfOwnThread(unsigned long processId, unsigned long threadId) {
  if (processId == 0 || threadId == 0) {
    return false;
  }
  // Compare-and-swap under the ready lock: remove the token only if
  // it still belongs to this pid+tid. A newer activation (this or
  // another thread) that published after our snapshot survives.
  WriterLock readyLock(kTargetReadyMutexName, TargetReadyProcessMutex());
  if (readyLock.TimedOut()) {
    return false;
  }
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, kTargetReadyRegKey, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  const auto current = ReadTargetReadyRaw(key);
  if (!current.has_value() ||
      !settings_detail::IsTargetReady(*current, static_cast<std::uint32_t>(processId),
                                      static_cast<std::uint32_t>(threadId))) {
    return false;
  }
  const LONG result = RegDeleteValueW(key.Get(), kTargetReadyValueName);
  return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
}

bool SettingsStore::EnsureSettingsRevisionSeeded(const SettingsState &state) {
  // Save's skip rule is the seed rule (see SettingsStore.h): missing or
  // odd revision always writes, stable-and-equal always skips.
  return Save(state);
}

bool SettingsStore::Save(const SettingsState &stateIn) {
  SettingsState incoming = stateIn;
  ClampSettings(incoming);

  WriterLock writerLock;
  if (writerLock.TimedOut()) {
    // Another process has held the writer mutex far longer than a Save
    // takes. Writing unlocked could interleave field writes and collide on
    // revision parity, so fail this Save instead of corrupting the state.
    return false;
  }

  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }

  // Re-read the persisted state under the writer lock: it may be newer than
  // the snapshot the caller derived `incoming` from.
  bool revisionExists = false;
  const settings_detail::SettingsRevision revision = ReadRevision(key, revisionExists);
  const SettingsState current = ReadSettingsState(key);

  SettingsState merged =
      settings_detail::ResolveSettingsMerge(SnapshotCacheCopy(), incoming, current, revision);
  ClampSettings(merged);

  if (settings_detail::ShouldSkipSettingsWrite(revisionExists, revision, merged, current)) {
    // Nothing to persist (e.g. Save(Load()), or only fields another process
    // already updated). Skip the field writes so the revision does not
    // churn, but still apply the indicator choice: the persisted choice is
    // `merged`, and Windows state may have drifted since it was saved.
    RememberSnapshot(merged, revision, true);
    return ApplyLanguageIndicatorSettingLocked(merged.hideLanguageIndicator,
                                               merged.hideTaskbarIndicatorExperimental, false);
  }

  // Save order is the torn-read contract: the odd begin revision is the
  // first entry written, then every field, and the even end revision is
  // published last, after the transaction below. Every value is written as
  // one transaction: the previous values are captured first and restored
  // on any failure, so a save that fails part-way never leaves a mix of
  // old and new settings behind (BUG-027). The revision entry itself is
  // never rolled back: restoring the pre-Save even revision would let a
  // reader that started before this Save mistake its torn field reads for
  // a consistent snapshot (same revision before and after). Instead the
  // even end revision is always published once the odd begin is out, even
  // after a field failure and rollback, so the revision only moves
  // forward and no reader is left burning retries on an odd revision.
  const settings_detail::SettingsRevision writeBegin =
      settings_detail::SettingsRevisionWriteBegin(revision);
  const settings_detail::SettingsRevision writeEnd =
      settings_detail::SettingsRevisionWriteEnd(writeBegin);
  const SettingsState &state = merged;
  const std::vector<SettingsEntry> entries = {
      {.name = kRevisionValueName, .value = writeBegin},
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
      {.name = L"DefaultLayout", .value = static_cast<DWORD>(state.defaultLayout)},
      {.name = L"CandidateCount", .value = static_cast<DWORD>(state.candidateCount)},
      {.name = L"OskSizePercent", .value = static_cast<DWORD>(state.oskSizePercent)},
      {.name = L"LargeText", .value = state.largeText ? 1u : 0u},
      {.name = L"ReduceAnimation", .value = state.reduceAnimation ? 1u : 0u},
      {.name = L"HideTaskbarIndicatorExperimental",
       .value = state.hideTaskbarIndicatorExperimental ? 1u : 0u},
  };

  bool oddRevisionPublished = false;
  bool rollbackOk = true;
  const bool fieldsOk = ApplySettingsTransaction<SettingsEntry, RegistryValueSnapshot>(
      entries,
      [&key](const SettingsEntry &entry, std::optional<RegistryValueSnapshot> &out) {
        return SnapshotRegistryValue(key.Get(), entry, out);
      },
      [&key, &oddRevisionPublished](const SettingsEntry &entry) {
        bool ok = false;
        if (const auto *dword = std::get_if<DWORD>(&entry.value)) {
          ok = key.SetDword(entry.name, *dword) == ERROR_SUCCESS;
        } else {
          ok = key.SetString(entry.name, std::get<std::wstring>(entry.value)) == ERROR_SUCCESS;
        }
        if (ok && entry.name == kRevisionValueName) {
          oddRevisionPublished = true;
        }
        return ok;
      },
      [&key, &rollbackOk](const SettingsEntry &entry,
                          const std::optional<RegistryValueSnapshot> &snapshot) {
        if (entry.name == kRevisionValueName) {
          // Never restore the old revision (see above); the even end
          // revision published below supersedes the odd begin.
          return true;
        }
        const bool ok = RestoreRegistryValue(key.Get(), entry, snapshot);
        rollbackOk = rollbackOk && ok;
        return ok;
      });

  if (!oddRevisionPublished) {
    // Snapshot capture failed before anything was written, or the odd
    // begin revision itself could not be published and the transaction
    // rolled back before touching any field. Nothing changed; do not
    // publish an end revision for a write phase that never started.
    return false;
  }

  // Always publish the even end revision once the odd begin is out, even
  // after a field failure: leaving the revision odd would make every later
  // Load burn its retries. On field failure the fields were rolled back to
  // `current`, so the state under the new even revision is the old state;
  // if the rollback itself partially failed the state is stable-but-mixed,
  // `fieldsOk` reports the failure, and the next successful Save rewrites
  // every field.
  const bool endPublished = key.SetDword(kRevisionValueName, writeEnd) == ERROR_SUCCESS;
  if (!fieldsOk) {
    if (endPublished && rollbackOk) {
      RememberSnapshot(current, writeEnd, true);
    }
    return false;
  }
  // Remember before the indicator apply: if the apply fails, the caller
  // rolls back with Save(previousSettings), and ResolveSettingsMerge needs
  // this exact-current snapshot to recognise that as a deliberate revert.
  // If the end revision could not be published the persisted revision is
  // the odd begin, so remember that instead.
  RememberSnapshot(merged, endPublished ? writeEnd : writeBegin, true);
  if (!endPublished) {
    return false;
  }

  // Applied here, inside Save, so every caller (Settings window, TSF
  // toggles, startup) gets the Windows indicator state that matches the
  // persisted choice without extra wiring. The apply is a no-op when
  // Windows already matches, so frequent saves stay cheap. Reporting
  // failure lets callers roll back to the previous settings, which
  // re-applies the previous indicator state. Still under the writer lock
  // so concurrent Saves cannot apply indicator choices out of order.
  return ApplyLanguageIndicatorSettingLocked(merged.hideLanguageIndicator,
                                             merged.hideTaskbarIndicatorExperimental, false);
}

bool SettingsStore::ApplyLanguageIndicatorSetting(bool hide, bool force) {
  // Serialized with Save so a startup force-apply cannot interleave with a
  // concurrent Save's indicator apply and leave Windows matching the older
  // persisted choice.
  WriterLock writerLock;
  if (writerLock.TimedOut()) {
    return false;
  }
  return ApplyLanguageIndicatorSettingLocked(hide, false, force);
}

namespace {

bool ApplyLanguageIndicatorSettingLocked(bool hide, bool experimental, bool force) {
  RegKey subornoKey;
  if (subornoKey.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) !=
      ERROR_SUCCESS) {
    return false;
  }
  DWORD previousShowStatusExisted = 0;
  const bool hasSavedPrevious = subornoKey.QueryDword(L"PreviousLangBarShowStatusExisted",
                                                      previousShowStatusExisted) == ERROR_SUCCESS;

  if (hide || experimental) {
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

    // Rank-3 guard: never record an already-hidden state as the
    // "previous" state. If the saved-state marker was lost (registry
    // wipe, partial delete) while Suborno's own hidden state is live,
    // capturing ShowStatus=3/legacy-off here would make uninstall
    // "restore" hidden and permanently lose the user's visible
    // pre-install state (CI 51682865959: Previous 4/1 became 3/0).
    // When both surfaces are already hidden/off this apply changes
    // nothing, so there is nothing to undo: leave the marker absent
    // and let uninstall/show leave Windows exactly as it is, which
    // also preserves a user who hid the indicator themselves.
    const bool alreadyHidden = currentShowStatusExisted &&
                               currentShowStatus == kLangBarShowStatusHidden &&
                               legacyEnabled == FALSE;
    if (!hasSavedPrevious && (!alreadyHidden || experimental)) {
      // Save the pre-Suborno Windows state before touching it. The
      // Existed flag is written last: its presence marks a complete
      // saved state, and it is never overwritten afterwards, so repeat
      // applies (and upgrades) keep the original values.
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
    if (experimental) {
      // Experimental taskbar-hide hypothesis (untested): the host --
      // never this shared store, which the TSF DLL also links -- turns
      // the legacy desktop bar ON with ShowStatus=Hidden. Here we only
      // save the previous state (above) and keep ShowStatus hidden, so
      // a DLL-side Save can never fight the host's legacy-ON state.
      // Turning the experiment off re-enters below (hide on: legacy
      // OFF again; hide off: exact previous state restored).
      return true;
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
  if (previousShowStatusExisted != 0) {
    if (langBarKey.SetDword(L"ShowStatus", previousShowStatus) != ERROR_SUCCESS) {
      return false;
    }
    // Live-refresh the restored surface for the known ShowStatus
    // values, whatever the saved legacy-bar state was: registry state
    // alone left the shell showing the old surface until sign-out.
    // Notify runs before the SPI restore below, because
    // ShowFloating can switch Windows back to the legacy desktop bar;
    // the saved legacy value must be the final word.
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
  } else {
    const LONG deleted = RegDeleteValueW(langBarKey.Get(), L"ShowStatus");
    if (deleted != ERROR_SUCCESS && deleted != ERROR_FILE_NOT_FOUND) {
      return false;
    }
    if (hasPreviousLegacy && previousLegacyEnabled != 0) {
      // No saved ShowStatus and the legacy bar was on: refresh the
      // floating surface live so it reappears without a sign-out.
      NotifyLangBarVisibility(TF_SFT_SHOWNORMAL);
    }
  }
  if (hasPreviousLegacy && !SetLegacyLanguageBarEnabled(previousLegacyEnabled != 0)) {
    return false;
  }

  // Restored: drop the saved state so a later hide captures the
  // then-current Windows state afresh.
  RegDeleteValueW(subornoKey.Get(), L"PreviousLangBarShowStatus");
  RegDeleteValueW(subornoKey.Get(), L"PreviousLegacyLanguageBarEnabled");
  RegDeleteValueW(subornoKey.Get(), L"PreviousLangBarShowStatusExisted");
  return true;
}

} // namespace

void SettingsStore::NotifySettingsChanged() {
  // RegisterWindowMessageW is intentionally called outside DllMain/loader lock.
  // Function-local static initialization is thread-safe under C++11 and later.
  static const UINT settingsChangedMessage = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
  if (settingsChangedMessage == 0) {
    return;
  }
  // Top-level windows only: the host tray window receives this.
  // Microsoft documents HWND_BROADCAST as top-level windows, so it
  // never reaches the TSF settings watcher, which is message-only
  // (HWND_MESSAGE) in every app hosting the DLL. That gap left the
  // RegNotify thread as the only delivery path to target threads.
  SendNotifyMessageW(HWND_BROADCAST, settingsChangedMessage, 0, 0);
  // Direct delivery to each message-only watcher window, found by
  // class across processes. PostMessage only: never block on a
  // foreign thread, and bound the walk so a flood of same-class
  // windows cannot make a layout click unbounded. The message only
  // triggers a registry re-read in the receiver, so a foreign
  // same-class window receiving it is harmless. The RegNotify
  // thread remains as the independent second path; the revision
  // cache makes a duplicate reload cheap.
  HWND watcher = nullptr;
  for (int posted = 0; posted < 256; ++posted) {
    watcher = FindWindowExW(HWND_MESSAGE, watcher, SUBORNO_SETTINGS_WATCHER_CLASS, nullptr);
    if (watcher == nullptr) {
      break;
    }
    PostMessageW(watcher, settingsChangedMessage, 0, 0);
  }
}

namespace {

// Serializes learnt-choices read-modify-write across threads and
// processes (every app hosting the TSF DLL can record a choice). A
// separate mutex from the settings writer: the two stores are
// independent and must not block each other. TimedOut() callers skip
// their write instead of writing unlocked and lost-updating a peer.
class LearntChoicesLock {
public:
  LearntChoicesLock() : lock_(kLearntChoicesMutexName, ProcessMutex()) {}
  bool TimedOut() const {
    return lock_.TimedOut();
  }

private:
  static std::mutex &ProcessMutex() {
    static std::mutex mutex;
    return mutex;
  }
  WriterLock lock_;
};

std::filesystem::path LearntChoicesPath(const std::wstring &dir) {
  return std::filesystem::path(dir) / L"learnt_choices.tsv";
}

// Caller must hold LearntChoicesLock. Bounded read: at most
// kMaxLearntChoicesFileBytes are read, so a corrupt/huge file cannot
// make activation allocate without limit; a truncated tail line is
// dropped rather than parsed as a row.
settings_detail::LearntChoicesMap LoadLearntChoicesLocked(const std::wstring &dir) {
  std::ifstream in(LearntChoicesPath(dir), std::ios::binary);
  if (!in.is_open()) {
    return {};
  }
  std::string content(settings_detail::kMaxLearntChoicesFileBytes + 1, '\0');
  in.read(content.data(), static_cast<std::streamsize>(content.size()));
  content.resize(static_cast<std::size_t>(in.gcount()));
  if (content.size() > settings_detail::kMaxLearntChoicesFileBytes) {
    content.resize(settings_detail::kMaxLearntChoicesFileBytes);
    const std::size_t lastNewline = content.rfind('\n');
    content.resize(lastNewline == std::string::npos ? 0 : lastNewline + 1);
  }
  return settings_detail::ParseLearntChoicesTsv(content);
}

// Caller must hold LearntChoicesLock. Atomic replace: write a
// per-process/thread temp file in the same directory, flush+close,
// then MoveFileExW(REPLACE_EXISTING) over the store. A crash or a
// concurrent reader therefore sees the old complete file or the new
// complete file, never a truncated one. Replace can fail with a
// sharing violation while another process has the store open for
// reading (no FILE_SHARE_DELETE), so retry briefly; on final failure
// the temp file is removed and the old store is left intact.
bool WriteLearntChoicesLocked(const std::wstring &dir, const settings_detail::LearntChoicesMap &map,
                              std::string_view priorityKey = {}) {
  const std::string content = settings_detail::SerializeLearntChoicesTsv(map, priorityKey);
  const std::filesystem::path path = LearntChoicesPath(dir);
  std::filesystem::path tempPath = path;
  tempPath += L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." +
              std::to_wstring(GetCurrentThreadId());
  {
    std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
      return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) {
      out.close();
      DeleteFileW(tempPath.c_str());
      return false;
    }
  }
  for (int attempt = 0; attempt < 50; ++attempt) {
    if (MoveFileExW(tempPath.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE) {
      return true;
    }
    const DWORD error = GetLastError();
    if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) {
      break;
    }
    Sleep(10);
  }
  DeleteFileW(tempPath.c_str());
  return false;
}

} // namespace

namespace {

// Caller must hold LearntChoicesLock: the bump is part of the same
// serialized write as the file change it announces, so a reader that
// sees the new revision can load the new store. Best-effort: if the
// registry write fails, the file change still stands and the next
// activation loads it; only the live in-memory refresh is lost.
void BumpLearntRevision(const wchar_t *valueName) {
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return;
  }
  DWORD current = 0;
  if (key.QueryDword(valueName, current) != ERROR_SUCCESS) {
    current = 0;
  }
  key.SetDword(valueName, current + 1U);
}

} // namespace

std::unordered_map<std::string, std::string> SettingsStore::LoadLearntChoices() {
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return {};
  }
  // Under the writer lock so the read cannot race a replace on a
  // filesystem/handle combination that would fail or tear; loads run
  // at activation, not per keystroke. On timeout return empty rather
  // than an unlocked possibly-torn snapshot: the next activation
  // retries, and no choice is promoted from a corrupt read.
  const LearntChoicesLock lock;
  if (lock.TimedOut()) {
    return {};
  }
  return LoadLearntChoicesLocked(dir);
}

void SettingsStore::SaveLearntChoice(const std::string &storageKeyUtf8,
                                     const std::string &chosenUtf8) {
  const auto parts = ParseLearntChoiceStorageKey(storageKeyUtf8);
  if (!parts.has_value() || !settings_detail::IsPersistableLearntChoiceField(chosenUtf8)) {
    // Refuse to write an unscoped row: keyed by raw keys alone it would
    // be promoted in every layout after a restart. Callers build the
    // key with LearntChoiceStorageKey(layout, rawKeys).
    return;
  }
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return;
  }
  // Read-modify-write entirely under the lock: re-reading inside it is
  // what prevents two processes recording different choices from
  // lost-updating each other.
  const LearntChoicesLock lock;
  if (lock.TimedOut()) {
    return;
  }
  auto map = LoadLearntChoicesLocked(dir);
  // The scoped row supersedes any legacy unscoped row for the same raw
  // keys, which would otherwise bind to whatever layout is active at
  // the next load and could shadow or leak this choice.
  map.erase(std::string(parts->rawKeys));
  const std::string canonicalKey = LearntChoiceStorageKey(parts->layout, parts->rawKeys);
  map[canonicalKey] = chosenUtf8;
  WriteLearntChoicesLocked(dir, map, canonicalKey);
  BumpLearntRevision(kLearntChoicesRevisionValue.data());
}

void SettingsStore::SaveLearntChoices(
    const std::unordered_map<std::string, std::string> &choicesByStorageKey) {
  settings_detail::LearntChoicesMap incoming;
  for (const auto &[key, chosenUtf8] : choicesByStorageKey) {
    const auto parts = ParseLearntChoiceStorageKey(key);
    if (parts.has_value() && settings_detail::IsPersistableLearntChoiceField(chosenUtf8)) {
      incoming[LearntChoiceStorageKey(parts->layout, parts->rawKeys)] = chosenUtf8;
    }
  }
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return;
  }
  const LearntChoicesLock lock;
  if (lock.TimedOut()) {
    return;
  }
  // Migration rewrite, but not a blind replace: the caller's snapshot
  // may predate a choice another process just saved. Merge back any
  // current row the rewrite does not supersede -- scoped rows absent
  // from `incoming`, and legacy rows whose raw keys have no scoped row
  // in `incoming` (not yet bound; dropping them would lose the
  // choice). A legacy row superseded by an incoming scoped row is
  // dropped, exactly as the migration intends.
  auto merged = incoming;
  for (const auto &[key, chosenUtf8] : LoadLearntChoicesLocked(dir)) {
    if (merged.contains(key)) {
      continue;
    }
    if (const auto parts = ParseLearntChoiceStorageKey(key); !parts.has_value()) {
      bool superseded = false;
      for (const auto &[incomingKey, incomingChosen] : incoming) {
        const auto incomingParts = ParseLearntChoiceStorageKey(incomingKey);
        if (incomingParts.has_value() && incomingParts->rawKeys == key) {
          superseded = true;
          break;
        }
      }
      if (superseded) {
        continue;
      }
    }
    merged[key] = chosenUtf8;
  }
  WriteLearntChoicesLocked(dir, merged);
  BumpLearntRevision(kLearntChoicesRevisionValue.data());
}

void SettingsStore::RemoveLearntChoice(const std::string &storageKeyUtf8) {
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return;
  }
  // Prune is also read-modify-write under the same lock, so it cannot
  // resurrect a row a peer just removed or drop a row a peer just saved.
  const LearntChoicesLock lock;
  if (lock.TimedOut()) {
    return;
  }
  auto map = LoadLearntChoicesLocked(dir);
  std::size_t erased = map.erase(storageKeyUtf8);
  if (const auto parts = ParseLearntChoiceStorageKey(storageKeyUtf8); parts.has_value()) {
    // Also drop the canonical spelling and any legacy unscoped row for
    // the same raw keys, so a pruned choice cannot be resurrected from
    // either on the next load.
    erased += map.erase(LearntChoiceStorageKey(parts->layout, parts->rawKeys));
    erased += map.erase(std::string(parts->rawKeys));
  }
  if (erased == 0) {
    return;
  }
  WriteLearntChoicesLocked(dir, map);
  BumpLearntRevision(kLearntChoicesRevisionValue.data());
}

bool SettingsStore::ClearLearntWords() {
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return false;
  }
  const LearntChoicesLock lock;
  if (lock.TimedOut()) {
    return false;
  }
  const std::wstring path = dir + L"\\learnt_words.tsv";
  if (DeleteFileW(path.c_str()) == FALSE && GetLastError() != ERROR_FILE_NOT_FOUND) {
    return false;
  }
  // Next-word learning lives only in each engine's memory (the file is
  // legacy), so the revision bump + settings notification are what
  // actually clear it in already-open apps.
  BumpLearntRevision(kLearntWordsClearRevisionValue.data());
  return true;
}

bool SettingsStore::ClearCandidateChoices() {
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) {
    return false;
  }
  // Delete-all under the same lock as Save/Remove, so a clear cannot
  // interleave with a peer's read-modify-write and resurrect cleared
  // rows (or be undone by one). Default-keep on uninstall is the
  // installer's policy and is untouched here.
  const LearntChoicesLock lock;
  if (lock.TimedOut()) {
    return false;
  }
  if (DeleteFileW(LearntChoicesPath(dir).c_str()) == FALSE &&
      GetLastError() != ERROR_FILE_NOT_FOUND) {
    return false;
  }
  BumpLearntRevision(kLearntChoicesRevisionValue.data());
  return true;
}

} // namespace suborno::tsf
