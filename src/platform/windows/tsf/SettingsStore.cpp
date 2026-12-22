// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SettingsStore.h"
#include "Define.h"
#include "Globals.h"
#include "RegKey.h"
#include "SettingsTransaction.h"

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
  const wchar_t *name;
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
  readBool(L"SuggestionCandidates", st.suggestionCandidates);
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
  const std::vector<SettingsEntry> entries = {
      {L"PhoneticCorrection", state.phoneticAutoCorrect ? 1u : 0u},
      {L"TypingStyle", static_cast<DWORD>(state.typingStyle)},
      {L"ImeEnabled", state.imeEnabled ? 1u : 0u},
      {L"CurrentLayout", static_cast<DWORD>(state.currentLayout)},
      {L"EnabledLayouts", FormatEnabledLayouts(state.enabledLayouts)},

      // General tab
      {L"RememberLastLayout", state.rememberLastLayout ? 1u : 0u},
      {L"StartAs", static_cast<DWORD>(state.startAs)},
      {L"SwitchingMode", static_cast<DWORD>(state.switchingMode)},

      // Interface tab
      {L"Theme", static_cast<DWORD>(state.theme)},
      {L"ShowCandidateWindow", state.showCandidateWindow ? 1u : 0u},
      {L"NextWordPrediction", state.nextWordPrediction ? 1u : 0u},
      {L"SuggestionCandidates", state.suggestionCandidates ? 1u : 0u},
      {L"Orientation", static_cast<DWORD>(state.orientation)},
      {L"FixedHeight", state.fixedHeight ? 1u : 0u},
      {L"UseOsDefaultBanglaFont", state.useOsDefaultBanglaFont ? 1u : 0u},
      {L"EnableSlidingEffect", state.enableSlidingEffect ? 1u : 0u},
      {L"FollowMousePointer", state.followMousePointer ? 1u : 0u},
      {L"RememberTopbarPosition", state.rememberTopbarPosition ? 1u : 0u},

      // Topbar tab
      {L"TopbarVisible", state.topbarVisible ? 1u : 0u},
      {L"TopbarX", static_cast<DWORD>(state.topbarX)},
      {L"TopbarY", static_cast<DWORD>(state.topbarY)},
      {L"EnableIdleDimming", state.enableIdleDimming ? 1u : 0u},
      {L"IdleOpacityPercent", static_cast<DWORD>(state.idleOpacityPercent)},
      {L"IdleTimeSeconds", static_cast<DWORD>(state.idleTimeSeconds)},

      // Input tab
      {L"LayoutShortcut", static_cast<DWORD>(state.layoutShortcut)},
      {L"DisableEncodingShortcut", state.disableEncodingShortcut ? 1u : 0u},
      {L"MapNumpadToBanglaNumbers", state.mapNumpadToBanglaNumbers ? 1u : 0u},
      {L"ChangeLocaleToBnBD", state.changeLocaleToBnBD ? 1u : 0u},
      {L"IgnoreCapsLock", state.ignoreCapsLock ? 1u : 0u},
      {L"SelectCandidateWithNumbers", state.selectCandidateWithNumbers ? 1u : 0u},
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
