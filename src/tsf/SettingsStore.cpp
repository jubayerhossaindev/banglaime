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

bool SettingsStore::GetLastWriteStamp(std::uint64_t& stamp) {
  stamp = 0;
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_QUERY_VALUE) != ERROR_SUCCESS) {
    return false;
  }

  FILETIME lastWriteTime{};
  const LONG result = RegQueryInfoKeyW(
      key.Get(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
      nullptr, nullptr, nullptr, nullptr, &lastWriteTime);
  if (result != ERROR_SUCCESS) return false;

  ULARGE_INTEGER value{};
  value.LowPart = lastWriteTime.dwLowDateTime;
  value.HighPart = lastWriteTime.dwHighDateTime;
  stamp = value.QuadPart;
  return true;
}

SettingsState SettingsStore::Load() {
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

bool SettingsStore::Save(const SettingsState& stateIn) {
  SettingsState state = stateIn;
  ClampSettings(state);

  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  bool ok = true;
  auto writeBool = [&](const wchar_t* name, bool val) {
    ok &= (key.SetDword(name, val ? 1u : 0u) == ERROR_SUCCESS);
  };
  auto writeDword = [&](const wchar_t* name, DWORD val) {
    ok &= (key.SetDword(name, val) == ERROR_SUCCESS);
  };

  writeBool(L"PhoneticCorrection", state.phoneticAutoCorrect);
  writeDword(L"TypingStyle", static_cast<DWORD>(state.typingStyle));
  writeBool(L"ImeEnabled", state.imeEnabled);
  writeDword(L"CurrentLayout", static_cast<DWORD>(state.currentLayout));
  ok &= (key.SetString(L"EnabledLayouts", FormatEnabledLayouts(state.enabledLayouts)) == ERROR_SUCCESS);

  // General tab
  writeBool(L"RememberLastLayout", state.rememberLastLayout);
  writeDword(L"StartAs", static_cast<DWORD>(state.startAs));
  writeDword(L"SwitchingMode", static_cast<DWORD>(state.switchingMode));

  // Interface tab
  writeDword(L"Theme", static_cast<DWORD>(state.theme));
  writeBool(L"ShowCandidateWindow", state.showCandidateWindow);
  writeBool(L"NextWordPrediction", state.nextWordPrediction);
  writeDword(L"Orientation", static_cast<DWORD>(state.orientation));
  writeBool(L"FixedHeight", state.fixedHeight);
  writeBool(L"UseOsDefaultBanglaFont", state.useOsDefaultBanglaFont);
  writeBool(L"EnableSlidingEffect", state.enableSlidingEffect);
  writeBool(L"FollowMousePointer", state.followMousePointer);
  writeBool(L"RememberTopbarPosition", state.rememberTopbarPosition);

  // Topbar tab
  writeBool(L"TopbarVisible", state.topbarVisible);
  writeDword(L"TopbarX", static_cast<DWORD>(state.topbarX));
  writeDword(L"TopbarY", static_cast<DWORD>(state.topbarY));
  writeBool(L"EnableIdleDimming", state.enableIdleDimming);
  writeDword(L"IdleOpacityPercent", static_cast<DWORD>(state.idleOpacityPercent));
  writeDword(L"IdleTimeSeconds", static_cast<DWORD>(state.idleTimeSeconds));

  // Input tab
  writeDword(L"LayoutShortcut", static_cast<DWORD>(state.layoutShortcut));
  writeBool(L"DisableEncodingShortcut", state.disableEncodingShortcut);
  writeBool(L"MapNumpadToBanglaNumbers", state.mapNumpadToBanglaNumbers);
  writeBool(L"ChangeLocaleToBnBD", state.changeLocaleToBnBD);
  writeBool(L"IgnoreCapsLock", state.ignoreCapsLock);
  writeBool(L"SelectCandidateWithNumbers", state.selectCandidateWithNumbers);

  return ok;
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
