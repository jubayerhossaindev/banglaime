// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Windows regression test for atomic settings snapshots and merge-safe rollback.

#include "../src/tsf/Define.h"
#include "../src/tsf/SettingsStore.h"

#include <windows.h>

#include <atomic>
#include <iostream>
#include <thread>

namespace {
using suborno::engine::LayoutId;
using suborno::engine::SettingsState;
using suborno::engine::ThemeId;
using suborno::engine::TypingStyle;
using suborno::tsf::SettingsStore;

bool Check(bool condition, const wchar_t* message) {
  if (!condition) std::wcerr << L"[FAIL] " << message << L"\n";
  return condition;
}

struct RestoreOnExit {
  SettingsState original;
  ~RestoreOnExit() { SettingsStore::Save(original); }
};

SettingsState PatternA() {
  SettingsState state;
  state.theme = ThemeId::Classic;
  state.idleTimeSeconds = 5;
  state.idleOpacityPercent = 20;
  state.topbarX = 111;
  return state;
}

SettingsState PatternB() {
  SettingsState state;
  state.theme = ThemeId::Silk;
  state.idleTimeSeconds = 55;
  state.idleOpacityPercent = 90;
  state.topbarX = 222;
  return state;
}

bool IsCompletePattern(const SettingsState& state) {
  const bool isA = state.theme == ThemeId::Classic &&
      state.idleTimeSeconds == 5 && state.idleOpacityPercent == 20 &&
      state.topbarX == 111;
  const bool isB = state.theme == ThemeId::Silk &&
      state.idleTimeSeconds == 55 && state.idleOpacityPercent == 90 &&
      state.topbarX == 222;
  return isA || isB;
}
}  // namespace

int wmain() {
  RestoreOnExit restore{SettingsStore::Load()};
  bool ok = true;

  SettingsState initial = PatternA();
  initial.currentLayout = LayoutId::BornoPhonetic;
  initial.typingStyle = TypingStyle::Normal;
  initial.imeEnabled = true;
  initial.showCandidateWindow = true;
  initial.nextWordPrediction = true;
  ok &= Check(SettingsStore::Save(initial), L"single-value settings snapshot save");
  SettingsState loaded = SettingsStore::Load();
  ok &= Check(loaded.theme == initial.theme &&
              loaded.idleTimeSeconds == initial.idleTimeSeconds &&
              loaded.topbarX == initial.topbarX &&
              loaded.currentLayout == initial.currentLayout &&
              loaded.imeEnabled == initial.imeEnabled,
              L"complete settings snapshot round trip");

  HKEY settingsKey = nullptr;
  const LONG openResult = RegOpenKeyExW(
      HKEY_CURRENT_USER, SUBORNO_REG_KEY, 0, KEY_QUERY_VALUE, &settingsKey);
  ok &= Check(openResult == ERROR_SUCCESS, L"open settings registry key");
  if (openResult == ERROR_SUCCESS) {
    DWORD type = REG_NONE;
    DWORD bytes = 0;
    const LONG queryResult = RegQueryValueExW(
        settingsKey, L"SettingsStateV1", nullptr, &type, nullptr, &bytes);
    ok &= Check(queryResult == ERROR_SUCCESS && type == REG_BINARY && bytes > 0,
                L"settings are committed as one versioned REG_BINARY value");
    RegCloseKey(settingsKey);
  }

  SettingsState previous;
  SettingsState updated;
  ok &= Check(SettingsStore::UpdateLayoutAndStyle(
                  LayoutId::AvroPhonetic, TypingStyle::Normal,
                  previous, updated),
              L"atomic layout update");
  ok &= Check(updated.currentLayout == LayoutId::AvroPhonetic && updated.imeEnabled,
              L"layout transaction enables and persists the requested profile");

  // Simulate a TSF-side option update while the app waits for activation.
  // The failed layout's rollback must not overwrite this unrelated setting.
  SettingsState concurrent = SettingsStore::Load();
  concurrent.showCandidateWindow = false;
  concurrent.theme = ThemeId::Pearl;
  concurrent.imeEnabled = false;
  ok &= Check(SettingsStore::Save(concurrent), L"simulate concurrent TSF setting update");
  ok &= Check(SettingsStore::RollbackLayoutAndStyle(
                  previous, LayoutId::AvroPhonetic, TypingStyle::Normal, true),
              L"merge-safe layout rollback");
  loaded = SettingsStore::Load();
  ok &= Check(loaded.currentLayout == previous.currentLayout &&
              loaded.typingStyle == previous.typingStyle &&
              loaded.imeEnabled == previous.imeEnabled,
              L"failed activation restores only the previous layout fields");
  ok &= Check(!loaded.showCandidateWindow && loaded.theme == ThemeId::Pearl &&
              !loaded.imeEnabled,
              L"concurrent TSF preferences and IME-mode change survive layout rollback");

  // A stale settings window may submit while TSF changes another field.
  const SettingsState baseline = SettingsStore::Load();
  SettingsState requested = baseline;
  requested.theme = ThemeId::Cream;
  concurrent = SettingsStore::Load();
  concurrent.nextWordPrediction = false;
  ok &= Check(SettingsStore::Save(concurrent), L"simulate concurrent prediction update");
  SettingsState merged;
  ok &= Check(SettingsStore::SaveMerged(baseline, requested, merged),
              L"merge stale UI edits into latest settings");
  loaded = SettingsStore::Load();
  ok &= Check(loaded.theme == ThemeId::Cream,
              L"caller-owned changed field is committed when no conflict exists");
  ok &= Check(!loaded.nextWordPrediction,
              L"concurrent TSF field survives stale UI save");

  // Readers must only observe a whole snapshot while multiple writers race.
  std::atomic<bool> finished = false;
  std::atomic<bool> coherent = true;
  if (SettingsStore::Save(PatternA())) {
    std::thread reader([&] {
      while (!finished.load(std::memory_order_acquire)) {
        if (!IsCompletePattern(SettingsStore::Load())) {
          coherent.store(false, std::memory_order_release);
          break;
        }
      }
    });
    std::thread writerA([&] {
      for (int i = 0; i < 100; ++i) {
        if (!SettingsStore::Save(PatternA()))
          coherent.store(false, std::memory_order_release);
      }
    });
    std::thread writerB([&] {
      for (int i = 0; i < 100; ++i) {
        if (!SettingsStore::Save(PatternB()))
          coherent.store(false, std::memory_order_release);
      }
    });
    writerA.join();
    writerB.join();
    finished.store(true, std::memory_order_release);
    reader.join();
    ok &= Check(coherent.load(std::memory_order_acquire),
                L"concurrent readers never observe a torn settings snapshot");
  } else {
    ok &= Check(false, L"prepare concurrent snapshot stress test");
  }

  if (ok) std::wcout << L"[PASS] atomic snapshot, merge, rollback, and concurrency regressions.\n";
  return ok ? 0 : 1;
}
