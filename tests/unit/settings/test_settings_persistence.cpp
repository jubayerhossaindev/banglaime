// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SettingsTransfer.h"
#include "Types.h"
#include "test_framework.h"

#include <array>
#include <cstddef>
#include <cstdint>

// BUG-013: registry persistence itself needs Windows, but the portable half
// of the save/load path is ClampSettings, which both SettingsStore::Load and
// SettingsStore::Save run. These tests pin its boundary and invalid-value
// behavior so a corrupted or legacy persisted value can never resurrect an
// out-of-range setting after restart.

using namespace suborno::engine;

namespace {
template <typename Enum> Enum InvalidEnum(uint32_t raw) {
  return static_cast<Enum>(raw); // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
}
} // namespace

SUBORNO_TEST(SettingsPersistence, DefaultsAreAlreadyValid) {
  SettingsState st;
  const SettingsState before = st;
  ClampSettings(st);
  EXPECT_EQ(st.currentLayout, before.currentLayout);
  EXPECT_EQ(st.enabledLayouts.size(), before.enabledLayouts.size());
  EXPECT_EQ(st.idleOpacityPercent, before.idleOpacityPercent);
  EXPECT_EQ(st.idleTimeSeconds, before.idleTimeSeconds);
  EXPECT_EQ(st.theme, before.theme);
  EXPECT_EQ(st.layoutShortcut, before.layoutShortcut);
}

SUBORNO_TEST(SettingsPersistence, SliderBoundariesAreKeptAndClamped) {
  SettingsState st;
  st.idleOpacityPercent = 10;
  st.idleTimeSeconds = 1;
  ClampSettings(st);
  EXPECT_EQ(st.idleOpacityPercent, 10);
  EXPECT_EQ(st.idleTimeSeconds, 1);

  st.idleOpacityPercent = 100;
  st.idleTimeSeconds = 60;
  ClampSettings(st);
  EXPECT_EQ(st.idleOpacityPercent, 100);
  EXPECT_EQ(st.idleTimeSeconds, 60);

  st.idleOpacityPercent = 9;
  st.idleTimeSeconds = 0;
  ClampSettings(st);
  EXPECT_EQ(st.idleOpacityPercent, 10);
  EXPECT_EQ(st.idleTimeSeconds, 1);

  st.idleOpacityPercent = 101;
  st.idleTimeSeconds = 61;
  ClampSettings(st);
  EXPECT_EQ(st.idleOpacityPercent, 100);
  EXPECT_EQ(st.idleTimeSeconds, 60);

  st.idleOpacityPercent = -50;
  st.idleTimeSeconds = -5;
  ClampSettings(st);
  EXPECT_EQ(st.idleOpacityPercent, 10);
  EXPECT_EQ(st.idleTimeSeconds, 1);
}

SUBORNO_TEST(SettingsPersistence, InvalidEnumsFallBackToDefaults) {
  SettingsState st;
  st.typingStyle = InvalidEnum<TypingStyle>(99);
  st.theme = InvalidEnum<ThemeId>(99);
  st.startAs = InvalidEnum<StartAsMode>(99);
  st.orientation = InvalidEnum<CandidateOrientation>(99);
  st.layoutShortcut = InvalidEnum<LayoutShortcut>(99);
  ClampSettings(st);
  EXPECT_EQ(st.typingStyle, TypingStyle::Normal);
  EXPECT_EQ(st.theme, ThemeId::Default);
  EXPECT_EQ(st.startAs, StartAsMode::LastState);
  EXPECT_EQ(st.orientation, CandidateOrientation::Vertical);
  EXPECT_EQ(st.layoutShortcut, LayoutShortcut::F10);
}

SUBORNO_TEST(SettingsPersistence, ValidEnumExtremesSurvive) {
  SettingsState st;
  st.typingStyle = TypingStyle::Traditional;
  st.theme = ThemeId::Green;
  st.startAs = StartAsMode::Bangla;
  st.orientation = CandidateOrientation::Horizontal;
  st.layoutShortcut = LayoutShortcut::CtrlAltB;
  ClampSettings(st);
  EXPECT_EQ(st.typingStyle, TypingStyle::Traditional);
  EXPECT_EQ(st.theme, ThemeId::Green);
  EXPECT_EQ(st.startAs, StartAsMode::Bangla);
  EXPECT_EQ(st.orientation, CandidateOrientation::Horizontal);
  EXPECT_EQ(st.layoutShortcut, LayoutShortcut::CtrlAltB);
}

SUBORNO_TEST(SettingsPersistence, EmptyOrAllInvalidEnabledLayoutsRestoreAvro) {
  SettingsState st;
  st.enabledLayouts = {};
  st.currentLayout = LayoutId::Probhat;
  ClampSettings(st);
  EXPECT_EQ(st.enabledLayouts.size(), std::size_t{1});
  EXPECT_EQ(st.enabledLayouts.front(), LayoutId::AvroPhonetic);
  EXPECT_EQ(st.currentLayout, LayoutId::AvroPhonetic);

  st.enabledLayouts = {
      InvalidEnum<LayoutId>(0),
      InvalidEnum<LayoutId>(4),
      InvalidEnum<LayoutId>(99),
  };
  st.currentLayout = InvalidEnum<LayoutId>(99);
  ClampSettings(st);
  EXPECT_EQ(st.enabledLayouts.size(), std::size_t{1});
  EXPECT_EQ(st.currentLayout, LayoutId::AvroPhonetic);
}

SUBORNO_TEST(SettingsPersistence, EnabledLayoutsDeduplicatedInOrder) {
  SettingsState st;
  st.enabledLayouts = {
      LayoutId::Probhat,      LayoutId::Khipro, LayoutId::Probhat,
      LayoutId::AvroPhonetic, LayoutId::Khipro,
  };
  st.currentLayout = LayoutId::Khipro;
  ClampSettings(st);
  EXPECT_EQ(st.enabledLayouts.size(), std::size_t{3});
  EXPECT_EQ(st.enabledLayouts.at(0), LayoutId::Probhat);
  EXPECT_EQ(st.enabledLayouts.at(1), LayoutId::Khipro);
  EXPECT_EQ(st.enabledLayouts.at(2), LayoutId::AvroPhonetic);
  EXPECT_EQ(st.currentLayout, LayoutId::Khipro);
}

SUBORNO_TEST(SettingsPersistence, CurrentLayoutOutsideEnabledSetMovesToFront) {
  SettingsState st;
  st.enabledLayouts = {LayoutId::National, LayoutId::Probhat};
  st.currentLayout = LayoutId::AvroPhonetic;
  ClampSettings(st);
  EXPECT_EQ(st.currentLayout, LayoutId::National);
}

SUBORNO_TEST(SettingsPersistence, LegacyPerAppSwitchingModeIsDiscarded) {
  SettingsState st;
  st.switchingMode = SwitchingMode::PerApp;
  ClampSettings(st);
  EXPECT_EQ(st.switchingMode, SwitchingMode::Global);
}

SUBORNO_TEST(SettingsPersistence, ClampIsIdempotentForSaveLoadRoundTrip) {
  SettingsState st;
  st.currentLayout = LayoutId::Khipro;
  st.enabledLayouts = {LayoutId::Khipro, LayoutId::AvroPhonetic};
  st.theme = ThemeId::Light;
  st.idleOpacityPercent = 33;
  st.idleTimeSeconds = 17;
  st.layoutShortcut = LayoutShortcut::CtrlAltB;
  ClampSettings(st);
  const SettingsState saved = st;
  // Simulating save -> restart -> load: clamping the persisted state again
  // must not drift any value.
  ClampSettings(st);
  EXPECT_EQ(st.currentLayout, saved.currentLayout);
  EXPECT_EQ(st.enabledLayouts.size(), saved.enabledLayouts.size());
  EXPECT_EQ(st.theme, saved.theme);
  EXPECT_EQ(st.idleOpacityPercent, saved.idleOpacityPercent);
  EXPECT_EQ(st.idleTimeSeconds, saved.idleTimeSeconds);
  EXPECT_EQ(st.layoutShortcut, saved.layoutShortcut);
}

SUBORNO_TEST(SettingsPersistence, BornoIsNotUserFacingAndSavedBornoMigratesToAvro) {
  // Owner decision 2026-12-25: Borno code stays, but Borno is no longer
  // offered. Defaults are Avro plus the four offered layouts, no Borno.
  const SettingsState defaults;
  EXPECT_EQ(defaults.currentLayout, LayoutId::AvroPhonetic);
  EXPECT_EQ(defaults.enabledLayouts.size(), std::size_t{4});
  for (const LayoutId layout : defaults.enabledLayouts) {
    EXPECT_TRUE(layout != LayoutId::BornoPhonetic);
  }

  // A saved Borno current/enabled state migrates safely to Avro; the
  // other offered layouts keep their order.
  SettingsState st;
  st.currentLayout = LayoutId::BornoPhonetic;
  st.enabledLayouts = {
      LayoutId::BornoPhonetic,
      LayoutId::Khipro,
      LayoutId::National,
      LayoutId::Probhat,
  };
  ClampSettings(st);
  EXPECT_EQ(st.currentLayout, LayoutId::AvroPhonetic);
  EXPECT_EQ(st.enabledLayouts.size(), std::size_t{4});
  EXPECT_EQ(st.enabledLayouts.at(0), LayoutId::AvroPhonetic);
  EXPECT_EQ(st.enabledLayouts.at(1), LayoutId::Khipro);
  EXPECT_EQ(st.enabledLayouts.at(2), LayoutId::National);
  EXPECT_EQ(st.enabledLayouts.at(3), LayoutId::Probhat);
}

SUBORNO_TEST(SettingsPersistence, OnlyLightDarkGreenThemesAndLegacyThemesMigrate) {
  // Owner decision 2026-12-25: only Light, Dark and Green themes are
  // offered. Saved legacy themes migrate to the nearest offered theme:
  // light legacy themes to Light, dark legacy themes to Dark (Default).
  struct Case {
    ThemeId saved;
    ThemeId expected;
  };
  constexpr std::array<Case, 10> cases{
      {
          {.saved = ThemeId::Default, .expected = ThemeId::Default},
          {.saved = ThemeId::Light, .expected = ThemeId::Light},
          {.saved = ThemeId::Air, .expected = ThemeId::Default},
          {.saved = ThemeId::Blue, .expected = ThemeId::Default},
          {.saved = ThemeId::Classic, .expected = ThemeId::Default},
          {.saved = ThemeId::Glass, .expected = ThemeId::Default},
          {.saved = ThemeId::Silk, .expected = ThemeId::Default},
          {.saved = ThemeId::Cream, .expected = ThemeId::Light},
          {.saved = ThemeId::Mist, .expected = ThemeId::Light},
          {.saved = ThemeId::Pearl, .expected = ThemeId::Light},
      },
  };
  for (const auto &c : cases) {
    SettingsState st;
    st.theme = c.saved;
    ClampSettings(st);
    EXPECT_EQ(st.theme, c.expected);
  }
}

SUBORNO_TEST(SettingsPersistence, StartAsLastStateMeansLastState) {
  // LastState preserves the last persisted mode in BOTH directions; it
  // must never force Bangla on after a deliberate English choice.
  EXPECT_FALSE(ResolveStartAsImeEnabled(StartAsMode::LastState, false));
  EXPECT_TRUE(ResolveStartAsImeEnabled(StartAsMode::LastState, true));
  // Explicit startup preferences force their mode at startup only.
  EXPECT_FALSE(ResolveStartAsImeEnabled(StartAsMode::English, true));
  EXPECT_FALSE(ResolveStartAsImeEnabled(StartAsMode::English, false));
  EXPECT_TRUE(ResolveStartAsImeEnabled(StartAsMode::Bangla, false));
  EXPECT_TRUE(ResolveStartAsImeEnabled(StartAsMode::Bangla, true));
  // Unknown value from a newer build keeps the last state.
  EXPECT_FALSE(ResolveStartAsImeEnabled(InvalidEnum<StartAsMode>(99), false));
  EXPECT_TRUE(ResolveStartAsImeEnabled(InvalidEnum<StartAsMode>(99), true));
}

SUBORNO_TEST(SettingsPersistence, MvpSettingsClampToOfferedValues) {
  SettingsState st;
  st.defaultLayout = LayoutId::BornoPhonetic;
  st.candidateCount = 7;
  st.oskSizePercent = 500;
  ClampSettings(st);
  EXPECT_EQ(st.defaultLayout, LayoutId::AvroPhonetic);
  EXPECT_EQ(st.candidateCount, 6);
  EXPECT_EQ(st.oskSizePercent, 150);

  st.defaultLayout = LayoutId::Probhat;
  st.candidateCount = 9;
  st.oskSizePercent = 40;
  ClampSettings(st);
  EXPECT_EQ(st.defaultLayout, LayoutId::Probhat);
  EXPECT_EQ(st.candidateCount, 9);
  EXPECT_EQ(st.oskSizePercent, 75);
}

SUBORNO_TEST(SettingsPersistence, ExportImportRoundTripAndRejectsBadFiles) {
  SettingsState st;
  st.currentLayout = LayoutId::Khipro;
  st.defaultLayout = LayoutId::Probhat;
  st.theme = ThemeId::Green;
  st.candidateCount = 9;
  st.oskSizePercent = 125;
  st.largeText = true;
  st.reduceAnimation = true;
  st.hideTaskbarIndicatorExperimental = true;
  st.suggestionCandidates = false;
  st.phoneticAutoCorrect = false;
  const auto importedOpt = ImportSettingsText(ExportSettingsText(st));
  EXPECT_TRUE(importedOpt.has_value());
  const SettingsState imported = importedOpt.value_or(SettingsState{});
  EXPECT_EQ(imported.currentLayout, LayoutId::Khipro);
  EXPECT_EQ(imported.defaultLayout, LayoutId::Probhat);
  EXPECT_EQ(imported.theme, ThemeId::Green);
  EXPECT_EQ(imported.candidateCount, 9);
  EXPECT_EQ(imported.oskSizePercent, 125);
  EXPECT_TRUE(imported.largeText);
  EXPECT_TRUE(imported.reduceAnimation);
  EXPECT_TRUE(imported.hideTaskbarIndicatorExperimental);
  EXPECT_FALSE(imported.suggestionCandidates);
  EXPECT_FALSE(imported.phoneticAutoCorrect);
  EXPECT_FALSE(ImportSettingsText("not a settings file").has_value());
  EXPECT_FALSE(ImportSettingsText("suborno-settings\t1\ntheme=999\n").has_value());
  EXPECT_FALSE(ImportSettingsText("suborno-settings\t1\ncurrentLayout=4\n").has_value());
}
