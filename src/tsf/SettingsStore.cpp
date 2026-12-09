// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SettingsStore.h"
#include "Define.h"
#include "Globals.h"
#include "RegKey.h"

#include <sstream>

namespace suborno::tsf {

using suborno::engine::LayoutId;
using suborno::engine::SettingsState;
using suborno::engine::TypingStyle;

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

}  // namespace

SettingsState SettingsStore::Load() {
  SettingsState st;
  RegKey key;
  if (key.Open(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ) != ERROR_SUCCESS) {
    return st;
  }

  DWORD dw = 0;
  if (key.QueryDword(L"PhoneticCorrection", dw) == ERROR_SUCCESS) {
    st.phoneticAutoCorrect = (dw != 0);
  }
  if (key.QueryDword(L"TypingStyle", dw) == ERROR_SUCCESS) {
    st.typingStyle = (dw == 1) ? TypingStyle::Traditional : TypingStyle::Normal;
  }
  if (key.QueryDword(L"ImeEnabled", dw) == ERROR_SUCCESS) {
    st.imeEnabled = (dw != 0);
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
  return st;
}

bool SettingsStore::Save(const SettingsState& state) {
  RegKey key;
  if (key.Create(HKEY_CURRENT_USER, SUBORNO_REG_KEY, KEY_READ | KEY_WRITE) != ERROR_SUCCESS) {
    return false;
  }
  bool ok = true;
  ok &= (key.SetDword(L"PhoneticCorrection", state.phoneticAutoCorrect ? 1 : 0) == ERROR_SUCCESS);
  ok &= (key.SetDword(L"TypingStyle", static_cast<DWORD>(state.typingStyle)) == ERROR_SUCCESS);
  ok &= (key.SetDword(L"ImeEnabled", state.imeEnabled ? 1 : 0) == ERROR_SUCCESS);
  ok &= (key.SetDword(L"CurrentLayout", static_cast<DWORD>(state.currentLayout)) == ERROR_SUCCESS);
  ok &= (key.SetString(L"EnabledLayouts", FormatEnabledLayouts(state.enabledLayouts)) == ERROR_SUCCESS);
  return ok;
}

void SettingsStore::NotifySettingsChanged() {
  if (g_wmSettingsChanged == 0) {
    g_wmSettingsChanged = RegisterWindowMessageW(SUBORNO_SYNC_MSG_NAME);
  }
  if (g_wmSettingsChanged != 0) {
    SendNotifyMessageW(HWND_BROADCAST, g_wmSettingsChanged, 0, 0);
  }
}

}  // namespace suborno::tsf
