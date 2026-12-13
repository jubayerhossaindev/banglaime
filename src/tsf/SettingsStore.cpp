// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SettingsStore.h"
#include "Define.h"
#include "Globals.h"
#include "RegKey.h"

#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

namespace suborno::tsf {

using namespace suborno::engine;

namespace {

std::vector<LayoutId> ParseEnabledLayouts(const std::wstring& csv) {
  std::vector<LayoutId> out;
  std::wstringstream ss(csv);
  std::wstring item;
  while (std::getline(ss, item, L',')) {
    if (item.empty()) continue;
    try {
      const unsigned long val = std::stoul(item);
      switch (val) {
        case 1: out.push_back(LayoutId::BornoPhonetic); break;
        case 2: out.push_back(LayoutId::Khipro); break;
        case 3: out.push_back(LayoutId::AvroPhonetic); break;
        case 5: out.push_back(LayoutId::National); break;
        case 6: out.push_back(LayoutId::Probhat); break;
        default: break;
      }
    } catch (...) {
    }
  }
  if (out.empty()) {
    out.push_back(LayoutId::BornoPhonetic);
  }
  return out;
}

std::wstring FormatEnabledLayouts(const std::vector<LayoutId>& layouts) {
  std::wstring out;
  for (size_t i = 0; i < layouts.size(); ++i) {
    if (i > 0) out += L",";
    out += std::to_wstring(static_cast<uint32_t>(layouts[i]));
  }
  if (out.empty()) out = L"1";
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

}  // namespace


SettingsState LoadLegacySettingsUnlocked();

namespace {

constexpr wchar_t kSettingsSnapshotValue[] = L"SettingsStateV1";
constexpr DWORD kSettingsSnapshotMagic = 0x53554253u;
constexpr DWORD kSettingsSnapshotVersion = 1u;
constexpr DWORD kMaximumPersistedLayouts = 32u;

struct PersistedSettingsV1 {
  DWORD magic, version, size;
  DWORD currentLayout, typingStyle, phoneticAutoCorrect, imeEnabled;
  DWORD enabledLayoutCount;
  DWORD enabledLayouts[kMaximumPersistedLayouts];
  DWORD rememberLastLayout, startAs, switchingMode, theme;
  DWORD showCandidateWindow, nextWordPrediction, orientation, fixedHeight;
  DWORD useOsDefaultBanglaFont, enableSlidingEffect, followMousePointer;
  DWORD rememberTopbarPosition, topbarVisible;
  LONG topbarX, topbarY;
  DWORD enableIdleDimming;
  LONG idleOpacityPercent, idleTimeSeconds;
  DWORD layoutShortcut, disableEncodingShortcut, mapNumpadToBanglaNumbers;
  DWORD changeLocaleToBnBD, ignoreCapsLock, selectCandidateWithNumbers;
};

class SettingsMutex final {
 public:
  SettingsMutex() noexcept {
    handle_ = CreateMutexW(nullptr, FALSE, L"Local\\SubornoIME_SettingsStore");
    if (!handle_) return;
    const DWORD wait = WaitForSingleObject(handle_, INFINITE);
    owns_ = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
    if (!owns_) {
      CloseHandle(handle_);
      handle_ = nullptr;
    }
  }
  ~SettingsMutex() {
    if (owns_) ReleaseMutex(handle_);
    if (handle_) CloseHandle(handle_);
  }
  SettingsMutex(const SettingsMutex&) = delete;
  SettingsMutex& operator=(const SettingsMutex&) = delete;
  bool IsLocked() const noexcept { return owns_; }
 private:
  HANDLE handle_ = nullptr;
  bool owns_ = false;
};

PersistedSettingsV1 EncodeSettings(const SettingsState& state) noexcept {
  PersistedSettingsV1 d{};
  d.magic = kSettingsSnapshotMagic;
  d.version = kSettingsSnapshotVersion;
  d.size = static_cast<DWORD>(sizeof(PersistedSettingsV1));
  d.currentLayout = static_cast<DWORD>(state.currentLayout);
  d.typingStyle = static_cast<DWORD>(state.typingStyle);
  d.phoneticAutoCorrect = state.phoneticAutoCorrect ? 1u : 0u;
  d.imeEnabled = state.imeEnabled ? 1u : 0u;
  d.enabledLayoutCount = static_cast<DWORD>(state.enabledLayouts.size());
  for (DWORD i = 0; i < d.enabledLayoutCount; ++i)
    d.enabledLayouts[i] = static_cast<DWORD>(state.enabledLayouts[i]);
  d.rememberLastLayout = state.rememberLastLayout ? 1u : 0u;
  d.startAs = static_cast<DWORD>(state.startAs);
  d.switchingMode = static_cast<DWORD>(state.switchingMode);
  d.theme = static_cast<DWORD>(state.theme);
  d.showCandidateWindow = state.showCandidateWindow ? 1u : 0u;
  d.nextWordPrediction = state.nextWordPrediction ? 1u : 0u;
  d.orientation = static_cast<DWORD>(state.orientation);
  d.fixedHeight = state.fixedHeight ? 1u : 0u;
  d.useOsDefaultBanglaFont = state.useOsDefaultBanglaFont ? 1u : 0u;
  d.enableSlidingEffect = state.enableSlidingEffect ? 1u : 0u;
  d.followMousePointer = state.followMousePointer ? 1u : 0u;
  d.rememberTopbarPosition = state.rememberTopbarPosition ? 1u : 0u;
  d.topbarVisible = state.topbarVisible ? 1u : 0u;
  d.topbarX = state.topbarX;
  d.topbarY = state.topbarY;
  d.enableIdleDimming = state.enableIdleDimming ? 1u : 0u;
  d.idleOpacityPercent = state.idleOpacityPercent;
  d.idleTimeSeconds = state.idleTimeSeconds;
  d.layoutShortcut = static_cast<DWORD>(state.layoutShortcut);
  d.disableEncodingShortcut = state.disableEncodingShortcut ? 1u : 0u;
  d.mapNumpadToBanglaNumbers = state.mapNumpadToBanglaNumbers ? 1u : 0u;
  d.changeLocaleToBnBD = state.changeLocaleToBnBD ? 1u : 0u;
  d.ignoreCapsLock = state.ignoreCapsLock ? 1u : 0u;
  d.selectCandidateWithNumbers = state.selectCandidateWithNumbers ? 1u : 0u;
  return d;
}

bool DecodeSettings(const PersistedSettingsV1& d, SettingsState& state) {
  if (d.magic != kSettingsSnapshotMagic || d.version != kSettingsSnapshotVersion ||
      d.size != static_cast<DWORD>(sizeof(PersistedSettingsV1)) ||
      d.enabledLayoutCount > kMaximumPersistedLayouts) return false;
  SettingsState decoded;
  decoded.currentLayout = static_cast<LayoutId>(d.currentLayout);
  decoded.typingStyle = static_cast<TypingStyle>(d.typingStyle);
  decoded.phoneticAutoCorrect = d.phoneticAutoCorrect != 0;
  decoded.imeEnabled = d.imeEnabled != 0;
  decoded.enabledLayouts.clear();
  for (DWORD i = 0; i < d.enabledLayoutCount; ++i)
    decoded.enabledLayouts.push_back(static_cast<LayoutId>(d.enabledLayouts[i]));
  decoded.rememberLastLayout = d.rememberLastLayout != 0;
  decoded.startAs = static_cast<StartAsMode>(d.startAs);
  decoded.switchingMode = static_cast<SwitchingMode>(d.switchingMode);
  decoded.theme = static_cast<ThemeId>(d.theme);
  decoded.showCandidateWindow = d.showCandidateWindow != 0;
  decoded.nextWordPrediction = d.nextWordPrediction != 0;
  decoded.orientation = static_cast<CandidateOrientation>(d.orientation);
  decoded.fixedHeight = d.fixedHeight != 0;
  decoded.useOsDefaultBanglaFont = d.useOsDefaultBanglaFont != 0;
  decoded.enableSlidingEffect = d.enableSlidingEffect != 0;
  decoded.followMousePointer = d.followMousePointer != 0;
  decoded.rememberTopbarPosition = d.rememberTopbarPosition != 0;
  decoded.topbarVisible = d.topbarVisible != 0;
  decoded.topbarX = d.topbarX;
  decoded.topbarY = d.topbarY;
  decoded.enableIdleDimming = d.enableIdleDimming != 0;
  decoded.idleOpacityPercent = d.idleOpacityPercent;
  decoded.idleTimeSeconds = d.idleTimeSeconds;
  decoded.layoutShortcut = static_cast<LayoutShortcut>(d.layoutShortcut);
  decoded.disableEncodingShortcut = d.disableEncodingShortcut != 0;
  decoded.mapNumpadToBanglaNumbers = d.mapNumpadToBanglaNumbers != 0;
  decoded.changeLocaleToBnBD = d.changeLocaleToBnBD != 0;
  decoded.ignoreCapsLock = d.ignoreCapsLock != 0;
  decoded.selectCandidateWithNumbers = d.selectCandidateWithNumbers != 0;
  ClampSettings(decoded);
  state = std::move(decoded);
  return true;
}

SettingsState LoadSettingsUnlocked() {
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) == ERROR_SUCCESS) {
    PersistedSettingsV1 snapshot{};
    DWORD type = REG_NONE;
    DWORD bytes = static_cast<DWORD>(sizeof(snapshot));
    const LONG result = RegQueryValueExW(
        key.Get(), kSettingsSnapshotValue, nullptr, &type,
        reinterpret_cast<LPBYTE>(&snapshot), &bytes);
    SettingsState decoded;
    if (result == ERROR_SUCCESS && type == REG_BINARY &&
        bytes == static_cast<DWORD>(sizeof(snapshot)) &&
        DecodeSettings(snapshot, decoded)) return decoded;
  }
  // Compatibility path for existing installs that stored individual values.
  return LoadLegacySettingsUnlocked();
}

bool SaveSettingsUnlocked(const SettingsState& stateIn) {
  SettingsState state = stateIn;
  ClampSettings(state);
  if (state.enabledLayouts.size() > kMaximumPersistedLayouts) return false;
  const PersistedSettingsV1 snapshot = EncodeSettings(state);
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_SET_VALUE) != ERROR_SUCCESS)
    return false;
  // One registry value is the commit point: readers observe the previous
  // complete snapshot or the next complete snapshot, never partial fields.
  return RegSetValueExW(
      key.Get(), kSettingsSnapshotValue, 0, REG_BINARY,
      reinterpret_cast<const BYTE*>(&snapshot),
      static_cast<DWORD>(sizeof(snapshot))) == ERROR_SUCCESS;
}

template <typename T>
void MergeChangedField(T& latest, const T& baseline, const T& requested) {
  if (requested != baseline && latest == baseline) latest = requested;
}

SettingsState MergeChangedSettings(
    const SettingsState& baseline,
    const SettingsState& requested,
    SettingsState latest) {
  MergeChangedField(latest.currentLayout, baseline.currentLayout, requested.currentLayout);
  MergeChangedField(latest.typingStyle, baseline.typingStyle, requested.typingStyle);
  MergeChangedField(latest.phoneticAutoCorrect, baseline.phoneticAutoCorrect, requested.phoneticAutoCorrect);
  MergeChangedField(latest.imeEnabled, baseline.imeEnabled, requested.imeEnabled);
  MergeChangedField(latest.enabledLayouts, baseline.enabledLayouts, requested.enabledLayouts);
  MergeChangedField(latest.rememberLastLayout, baseline.rememberLastLayout, requested.rememberLastLayout);
  MergeChangedField(latest.startAs, baseline.startAs, requested.startAs);
  MergeChangedField(latest.switchingMode, baseline.switchingMode, requested.switchingMode);
  MergeChangedField(latest.theme, baseline.theme, requested.theme);
  MergeChangedField(latest.showCandidateWindow, baseline.showCandidateWindow, requested.showCandidateWindow);
  MergeChangedField(latest.nextWordPrediction, baseline.nextWordPrediction, requested.nextWordPrediction);
  MergeChangedField(latest.orientation, baseline.orientation, requested.orientation);
  MergeChangedField(latest.fixedHeight, baseline.fixedHeight, requested.fixedHeight);
  MergeChangedField(latest.useOsDefaultBanglaFont, baseline.useOsDefaultBanglaFont, requested.useOsDefaultBanglaFont);
  MergeChangedField(latest.enableSlidingEffect, baseline.enableSlidingEffect, requested.enableSlidingEffect);
  MergeChangedField(latest.followMousePointer, baseline.followMousePointer, requested.followMousePointer);
  MergeChangedField(latest.rememberTopbarPosition, baseline.rememberTopbarPosition, requested.rememberTopbarPosition);
  MergeChangedField(latest.topbarVisible, baseline.topbarVisible, requested.topbarVisible);
  MergeChangedField(latest.topbarX, baseline.topbarX, requested.topbarX);
  MergeChangedField(latest.topbarY, baseline.topbarY, requested.topbarY);
  MergeChangedField(latest.enableIdleDimming, baseline.enableIdleDimming, requested.enableIdleDimming);
  MergeChangedField(latest.idleOpacityPercent, baseline.idleOpacityPercent, requested.idleOpacityPercent);
  MergeChangedField(latest.idleTimeSeconds, baseline.idleTimeSeconds, requested.idleTimeSeconds);
  MergeChangedField(latest.layoutShortcut, baseline.layoutShortcut, requested.layoutShortcut);
  MergeChangedField(latest.disableEncodingShortcut, baseline.disableEncodingShortcut, requested.disableEncodingShortcut);
  MergeChangedField(latest.mapNumpadToBanglaNumbers, baseline.mapNumpadToBanglaNumbers, requested.mapNumpadToBanglaNumbers);
  MergeChangedField(latest.changeLocaleToBnBD, baseline.changeLocaleToBnBD, requested.changeLocaleToBnBD);
  MergeChangedField(latest.ignoreCapsLock, baseline.ignoreCapsLock, requested.ignoreCapsLock);
  MergeChangedField(latest.selectCandidateWithNumbers, baseline.selectCandidateWithNumbers, requested.selectCandidateWithNumbers);
  ClampSettings(latest);
  return latest;
}

}  // namespace

SettingsState LoadLegacySettingsUnlocked() {
  SettingsState st;
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) != ERROR_SUCCESS) {
    return st;
  }

  auto readBool = [&](const wchar_t* name, bool& target) {
    DWORD dw = 0;
    if (key.QueryDword(name, dw) == ERROR_SUCCESS) {
      target = (dw != 0);
    }
  };
  auto readInt = [&](const wchar_t* name, int32_t& target) {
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
      case 1: st.currentLayout = LayoutId::BornoPhonetic; break;
      case 2: st.currentLayout = LayoutId::Khipro; break;
      case 3: st.currentLayout = LayoutId::AvroPhonetic; break;
      case 5: st.currentLayout = LayoutId::National; break;
      case 6: st.currentLayout = LayoutId::Probhat; break;
      default: break;
    }
  }
  std::wstring enabledCsv;
  if (key.QueryString(L"EnabledLayouts", enabledCsv) == ERROR_SUCCESS && !enabledCsv.empty()) {
    st.enabledLayouts = ParseEnabledLayouts(enabledCsv);
  }

  // General tab
  readBool(L"RememberLastLayout", st.rememberLastLayout);
  if (key.QueryDword(L"StartAs", dw) == ERROR_SUCCESS) {
    st.startAs = static_cast<StartAsMode>(dw);
  }
  if (key.QueryDword(L"SwitchingMode", dw) == ERROR_SUCCESS) {
    st.switchingMode = static_cast<SwitchingMode>(dw);
  }

  // Interface tab
  if (key.QueryDword(L"Theme", dw) == ERROR_SUCCESS) {
    st.theme = static_cast<ThemeId>(dw);
  }
  readBool(L"ShowCandidateWindow", st.showCandidateWindow);
  readBool(L"NextWordPrediction", st.nextWordPrediction);
  if (key.QueryDword(L"Orientation", dw) == ERROR_SUCCESS) {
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
  if (key.QueryDword(L"LayoutShortcut", dw) == ERROR_SUCCESS) {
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


bool SettingsStore::Save(const SettingsState& state) {
  SettingsMutex lock;
  return lock.IsLocked() && SaveSettingsUnlocked(state);
}

bool SettingsStore::SaveMerged(
    const SettingsState& baseline,
    const SettingsState& requested,
    SettingsState& savedState) {
  SettingsMutex lock;
  if (!lock.IsLocked()) return false;
  const SettingsState latest = LoadSettingsUnlocked();
  SettingsState merged = MergeChangedSettings(baseline, requested, latest);
  if (!SaveSettingsUnlocked(merged)) return false;
  savedState = std::move(merged);
  return true;
}

bool SettingsStore::UpdateLayoutAndStyle(
    LayoutId layout, TypingStyle style,
    SettingsState& previousState, SettingsState& updatedState) {
  SettingsMutex lock;
  if (!lock.IsLocked()) return false;
  SettingsState previous = LoadSettingsUnlocked();
  SettingsState updated = previous;
  updated.currentLayout = layout;
  updated.typingStyle = style;
  updated.imeEnabled = true;
  ClampSettings(updated);
  if (!SaveSettingsUnlocked(updated)) return false;
  previousState = std::move(previous);
  updatedState = std::move(updated);
  return true;
}

bool SettingsStore::RollbackLayoutAndStyle(
    const SettingsState& previousState,
    LayoutId expectedLayout,
    TypingStyle expectedStyle,
    bool expectedImeEnabled) {
  SettingsMutex lock;
  if (!lock.IsLocked()) return false;
  SettingsState latest = LoadSettingsUnlocked();
  if (latest.currentLayout != expectedLayout ||
      latest.typingStyle != expectedStyle) {
    // A newer layout request won; never overwrite it with a stale rollback.
    return true;
  }
  // Restore layout/style, but only restore IME mode if nobody changed it.
  latest.currentLayout = previousState.currentLayout;
  latest.typingStyle = previousState.typingStyle;
  if (latest.imeEnabled == expectedImeEnabled) {
    latest.imeEnabled = previousState.imeEnabled;
  }
  return SaveSettingsUnlocked(latest);
}

SettingsState SettingsStore::Load() {
  SettingsMutex lock;
  if (!lock.IsLocked()) {
    OutputDebugStringW(L"Suborno: could not acquire the settings-store mutex.\n");
    return SettingsState{};
  }
  return LoadSettingsUnlocked();
}

void SettingsStore::NotifySettingsChanged() {
  // RegisterWindowMessageW is intentionally called outside DllMain/loader lock.
  // Function-local static initialization is thread-safe under C++11 and later.
  static const UINT settingsChangedMessage =
      RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
  if (settingsChangedMessage != 0) {
    SendNotifyMessageW(HWND_BROADCAST, settingsChangedMessage, 0, 0);
  }
}

std::unordered_map<std::string, std::string> SettingsStore::LoadLearntChoices() {
  std::unordered_map<std::string, std::string> out;
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) return out;
  const std::filesystem::path path = std::filesystem::path(dir) / L"learnt_choices.tsv";
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) return out;
  std::string line;
  while (std::getline(in, line)) {
    const size_t tab = line.find('\t');
    if (tab != std::string::npos && tab > 0 && tab + 1 < line.size()) {
      out[line.substr(0, tab)] = line.substr(tab + 1);
    }
  }
  return out;
}

void SettingsStore::SaveLearntChoice(const std::string& rawKeysUtf8, const std::string& chosenUtf8) {
  if (rawKeysUtf8.empty() || chosenUtf8.empty()) return;
  auto map = LoadLearntChoices();
  map[rawKeysUtf8] = chosenUtf8;
  const std::wstring dir = GetUserSubornoDir();
  if (dir.empty()) return;
  const std::filesystem::path path = std::filesystem::path(dir) / L"learnt_choices.tsv";
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) return;
  for (const auto& [k, v] : map) {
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

}  // namespace suborno::tsf
