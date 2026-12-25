// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

// Portable core of SettingsStore's revision / lost-update mitigation. The
// registry and named-mutex halves are Windows-only; the protocol arithmetic,
// bounded-retry load, three-way merge, baseline selection, rollback
// resolution and unchanged-Save skip they rely on are exercised here.

#include "../../../src/core/common/Types.h"
#include "../../../src/platform/windows/tsf/SettingsStore.h"
#include "test_framework.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using suborno::engine::LayoutId;
using suborno::engine::SettingsState;
using suborno::engine::ThemeId;
using namespace suborno::tsf::settings_detail;

SUBORNO_TEST(SettingsStore, RevisionParityAndSaveOrder) {
  // Legacy state with no revision value reads as stable revision 0; the
  // first Save publishes odd 1 before fields and even 2 after them.
  EXPECT_TRUE(IsStableSettingsRevision(0));
  EXPECT_EQ(SettingsRevisionWriteBegin(0), 1U);
  EXPECT_FALSE(IsStableSettingsRevision(SettingsRevisionWriteBegin(0)));
  EXPECT_EQ(SettingsRevisionWriteEnd(1), 2U);
  EXPECT_TRUE(IsStableSettingsRevision(SettingsRevisionWriteEnd(1)));

  // Steady state: each Save advances the stable revision by exactly 2.
  EXPECT_EQ(SettingsRevisionWriteBegin(42), 43U);
  EXPECT_EQ(SettingsRevisionWriteEnd(43), 44U);
}

SUBORNO_TEST(SettingsStore, RevisionRecoversFromCrashedWriter) {
  // A writer that crashed mid-Save leaves an odd revision. The next writer
  // must publish a different odd revision (so a reader that saw the crashed
  // one cannot mistake the new write phase for it) and finish even.
  EXPECT_EQ(SettingsRevisionWriteBegin(7), 9U);
  EXPECT_EQ(SettingsRevisionWriteEnd(9), 10U);
}

SUBORNO_TEST(SettingsStore, RevisionWrapsWithoutBreakingParity) {
  constexpr SettingsRevision kMax = std::numeric_limits<SettingsRevision>::max();
  // Largest stable revision -> odd begin -> wraps to stable 0.
  EXPECT_EQ(SettingsRevisionWriteBegin(kMax - 1), kMax);
  EXPECT_EQ(SettingsRevisionWriteEnd(kMax), 0U);
  EXPECT_TRUE(IsStableSettingsRevision(SettingsRevisionWriteEnd(kMax)));
  // Crashed writer at the wrap point recovers to an odd begin, even end.
  EXPECT_EQ(SettingsRevisionWriteBegin(kMax), 1U);
  EXPECT_EQ(SettingsRevisionWriteEnd(1), 2U);
}

SUBORNO_TEST(SettingsStore, TornReadDetection) {
  // Stable and unmoved across the field reads: consistent.
  EXPECT_TRUE(SettingsRevisionReadIsConsistent(4, 4));
  // Writer was mid-Save when the read started.
  EXPECT_FALSE(SettingsRevisionReadIsConsistent(5, 5));
  // A whole Save landed while fields were being read: possibly torn.
  EXPECT_FALSE(SettingsRevisionReadIsConsistent(4, 6));
  // Writer started (and may still be running) during the read.
  EXPECT_FALSE(SettingsRevisionReadIsConsistent(4, 5));
  EXPECT_FALSE(SettingsRevisionReadIsConsistent(5, 6));
}

SUBORNO_TEST(SettingsStore, LoadRetriesPastTornReadToConsistentSnapshot) {
  SettingsState torn;
  torn.currentLayout = LayoutId::AvroPhonetic; // new layout, old theme: torn
  SettingsState consistent = torn;
  consistent.theme = ThemeId::Blue;

  int reads = 0;
  int pauses = 0;
  const SettingsLoadResult result = LoadSettingsWithBoundedRetry(
      [&] -> std::optional<SettingsReadAttempt> {
        ++reads;
        if (reads == 1) {
          return SettingsReadAttempt{
              .state = torn,
              .revisionBefore = 4,
              .revisionAfter = 6,
          }; // Save landed mid-read
        }
        if (reads == 2) {
          return SettingsReadAttempt{
              .state = torn,
              .revisionBefore = 7,
              .revisionAfter = 7,
          }; // writer still mid-Save
        }
        return SettingsReadAttempt{.state = consistent, .revisionBefore = 8, .revisionAfter = 8};
      },
      [&] { ++pauses; });

  EXPECT_EQ(reads, 3);
  EXPECT_EQ(pauses, 2);
  EXPECT_TRUE(SettingsStatesEqual(result.state, consistent));
  EXPECT_EQ(result.consistentRevision, std::optional<SettingsRevision>{8});
}

SUBORNO_TEST(SettingsStore, LoadOddCrashedWriterFallsBackBounded) {
  // A writer crashed mid-Save and left revision 7 odd forever. Load must
  // stop after the bounded attempts, return the last snapshot, and mark it
  // not-consistent so it never becomes a merge baseline.
  SettingsState last;
  last.topbarX = 123;
  int reads = 0;
  int pauses = 0;
  const SettingsLoadResult result = LoadSettingsWithBoundedRetry(
      [&] -> std::optional<SettingsReadAttempt> {
        ++reads;
        return SettingsReadAttempt{.state = last, .revisionBefore = 7, .revisionAfter = 7};
      },
      [&] { ++pauses; });

  EXPECT_EQ(reads, kMaxSettingsLoadAttempts);
  EXPECT_EQ(pauses, kMaxSettingsLoadAttempts - 1);
  EXPECT_TRUE(SettingsStatesEqual(result.state, last));
  EXPECT_FALSE(result.consistentRevision.has_value());
}

SUBORNO_TEST(SettingsStore, LoadLegacyMissingRevisionIsStable) {
  // No revision value yet: ReadRevision reports 0, and a 0 -> fields -> 0
  // read is a consistent snapshot of the legacy state.
  SettingsState legacy;
  legacy.imeEnabled = false;
  int reads = 0;
  const SettingsLoadResult result = LoadSettingsWithBoundedRetry(
      [&] -> std::optional<SettingsReadAttempt> {
        ++reads;
        return SettingsReadAttempt{.state = legacy, .revisionBefore = 0, .revisionAfter = 0};
      },
      [] {});

  EXPECT_EQ(reads, 1);
  EXPECT_TRUE(SettingsStatesEqual(result.state, legacy));
  EXPECT_EQ(result.consistentRevision, std::optional<SettingsRevision>{0});
}

SUBORNO_TEST(SettingsStore, LoadNoPersistedSettingsReturnsDefaults) {
  int reads = 0;
  const SettingsLoadResult result = LoadSettingsWithBoundedRetry(
      [&] -> std::optional<SettingsReadAttempt> {
        ++reads;
        return std::nullopt; // registry key absent
      },
      [] {});

  EXPECT_EQ(reads, 1);
  EXPECT_TRUE(SettingsStatesEqual(result.state, SettingsState{}));
  // Indicator hiding is optional and default off: a fresh install
  // must never touch the Windows indicator without explicit opt-in.
  EXPECT_FALSE(result.state.hideLanguageIndicator);
  EXPECT_FALSE(result.consistentRevision.has_value());
}

SUBORNO_TEST(SettingsStore, MergePreservesUntouchedFieldsChangedElsewhere) {
  const SettingsState baseline;
  SettingsState incoming = baseline;
  incoming.currentLayout = LayoutId::AvroPhonetic; // caller's own change
  SettingsState current = baseline;
  current.theme = ThemeId::Blue; // another process, after baseline load
  current.topbarX = 320;

  const SettingsState merged = MergeSettingsUpdate(baseline, incoming, current);
  EXPECT_EQ(merged.currentLayout, LayoutId::AvroPhonetic);
  EXPECT_EQ(merged.theme, ThemeId::Blue);
  EXPECT_EQ(merged.topbarX, 320);
}

SUBORNO_TEST(SettingsStore, MergeCallerChangeWinsOverConcurrentChange) {
  const SettingsState baseline;
  SettingsState incoming = baseline;
  incoming.idleOpacityPercent = 80;
  SettingsState current = baseline;
  current.idleOpacityPercent = 30; // same field changed elsewhere: last Save wins

  const SettingsState merged = MergeSettingsUpdate(baseline, incoming, current);
  EXPECT_EQ(merged.idleOpacityPercent, 80);
}

SUBORNO_TEST(SettingsStore, MergeNoCallerChangeKeepsCurrentExactly) {
  // Save(Load()) must be a no-op even if the persisted state moved on.
  const SettingsState baseline;
  SettingsState current = baseline;
  current.imeEnabled = false;
  current.enabledLayouts = {LayoutId::Khipro};

  const SettingsState merged = MergeSettingsUpdate(baseline, baseline, current);
  EXPECT_TRUE(SettingsStatesEqual(merged, current));
}

SUBORNO_TEST(SettingsStore, MergeCoversVectorBoolAndNewerFields) {
  const SettingsState baseline;
  SettingsState incoming = baseline;
  incoming.enabledLayouts = {LayoutId::AvroPhonetic, LayoutId::Probhat};
  incoming.ignoreCapsLock = true;
  SettingsState current = baseline;
  current.enabledLayouts = {LayoutId::National};
  current.mapNumpadToBanglaNumbers = false;
  // Fields that exist in this tree's persisted set: another process turned
  // the indicator back on and suggestions off; a stale Save must not
  // revert either.
  current.hideLanguageIndicator = false;
  current.suggestionCandidates = false;

  const SettingsState merged = MergeSettingsUpdate(baseline, incoming, current);
  EXPECT_TRUE(merged.enabledLayouts == incoming.enabledLayouts);
  EXPECT_TRUE(merged.ignoreCapsLock);
  EXPECT_FALSE(merged.mapNumpadToBanglaNumbers);
  EXPECT_FALSE(merged.hideLanguageIndicator);
  EXPECT_FALSE(merged.suggestionCandidates);
}

SUBORNO_TEST(SettingsStore, DiffCountCoversEveryPersistedField) {
  const SettingsState a;
  EXPECT_EQ(SettingsFieldDiffCount(a, a), 0);
  EXPECT_TRUE(SettingsStatesEqual(a, a));

  SettingsState b = a;
  b.topbarVisible = !b.topbarVisible;
  b.idleTimeSeconds += 1;
  b.enabledLayouts = {LayoutId::Khipro};
  EXPECT_EQ(SettingsFieldDiffCount(a, b), 3);
  EXPECT_FALSE(SettingsStatesEqual(a, b));

  // Every persisted field flipped away from its default: the field list
  // must count all 31, so a field added to SettingsState + registry code
  // but forgotten here fails this test instead of silently escaping merge.
  SettingsState all;
  all.currentLayout = LayoutId::Khipro;
  all.typingStyle = suborno::engine::TypingStyle::Traditional;
  all.phoneticAutoCorrect = false;
  all.imeEnabled = false;
  all.enabledLayouts = {LayoutId::Khipro};
  all.rememberLastLayout = false;
  all.hideLanguageIndicator = true; // default is false (opt-in)
  all.startAs = suborno::engine::StartAsMode::English;
  all.switchingMode = suborno::engine::SwitchingMode::PerApp;
  all.theme = ThemeId::Blue;
  all.showCandidateWindow = false;
  all.nextWordPrediction = false;
  all.suggestionCandidates = false;
  all.orientation = suborno::engine::CandidateOrientation::Horizontal;
  all.fixedHeight = true; // default is false (height follows count)
  all.useOsDefaultBanglaFont = false;
  all.enableSlidingEffect = false;
  all.followMousePointer = false;
  all.rememberTopbarPosition = false;
  all.topbarVisible = false;
  all.topbarX = 10;
  all.topbarY = 20;
  all.enableIdleDimming = false;
  all.idleOpacityPercent = 80;
  all.idleTimeSeconds = 30;
  all.layoutShortcut = suborno::engine::LayoutShortcut::CtrlAltB;
  all.disableEncodingShortcut = true;
  all.mapNumpadToBanglaNumbers = false;
  all.changeLocaleToBnBD = false;
  all.ignoreCapsLock = true;
  all.selectCandidateWithNumbers = false;
  EXPECT_EQ(SettingsFieldDiffCount(SettingsState{}, all), 31);
}

SUBORNO_TEST(SettingsStore, BaselineSelectionPicksClosestMostRecent) {
  const SettingsState older;
  SettingsState newer = older;
  newer.theme = ThemeId::Glass;
  const std::vector<SettingsSnapshot> snapshots = {
      {.state = older, .revision = 2},
      {
          .state = newer,
          .revision = 4,
      },
  };

  SettingsState incoming = newer;
  incoming.currentLayout = LayoutId::Khipro; // derived from `newer`, 1 diff
  const auto picked = SelectSettingsBaseline(snapshots, incoming);
  EXPECT_EQ(picked, std::optional<std::size_t>{1});

  // Exact match on the older snapshot still wins over a 1-diff newer one.
  const auto exact = SelectSettingsBaseline(snapshots, older);
  EXPECT_EQ(exact, std::optional<std::size_t>{0});
}

SUBORNO_TEST(SettingsStore, BaselineSelectionRejectsUnrelatedState) {
  const std::vector<SettingsSnapshot> snapshots = {{.state = SettingsState{}, .revision = 2}};
  SettingsState incoming;
  incoming.currentLayout = LayoutId::Probhat;
  incoming.typingStyle = suborno::engine::TypingStyle::Traditional;
  incoming.phoneticAutoCorrect = false;
  incoming.imeEnabled = false;
  incoming.enabledLayouts = {LayoutId::Probhat};
  incoming.rememberLastLayout = false;
  incoming.hideLanguageIndicator = false;
  incoming.startAs = suborno::engine::StartAsMode::English;
  incoming.theme = ThemeId::Silk;
  incoming.showCandidateWindow = false;
  incoming.nextWordPrediction = false;
  incoming.suggestionCandidates = false;
  incoming.orientation = suborno::engine::CandidateOrientation::Horizontal;
  incoming.fixedHeight = false;
  incoming.useOsDefaultBanglaFont = false;
  incoming.enableSlidingEffect = false;
  incoming.followMousePointer = false;
  incoming.rememberTopbarPosition = false;
  incoming.topbarVisible = false;
  incoming.topbarX = 10;
  incoming.topbarY = 20;
  incoming.enableIdleDimming = false;
  incoming.idleOpacityPercent = 99;
  EXPECT_TRUE(SettingsFieldDiffCount(snapshots[0].state, incoming) > kMaxBaselineFieldDiff);
  EXPECT_FALSE(SelectSettingsBaseline(snapshots, incoming).has_value());
  EXPECT_FALSE(SelectSettingsBaseline({}, incoming).has_value());
}

SUBORNO_TEST(SettingsStore, ResolveStaleSaveDoesNotRevertOtherProcess) {
  // This process loaded revision 4; another process then saved revision 6
  // (theme + indicator). A stale Save derived from revision 4 changing only
  // the layout must keep the other process's fields.
  const SettingsState baseline;
  SettingsState current = baseline;
  current.theme = ThemeId::Blue;
  current.hideLanguageIndicator = false;
  SettingsState incoming = baseline;
  incoming.currentLayout = LayoutId::AvroPhonetic;

  const std::vector<SettingsSnapshot> snapshots = {{.state = baseline, .revision = 4}};
  const SettingsState merged = ResolveSettingsMerge(snapshots, incoming, current, 6);
  EXPECT_EQ(merged.currentLayout, LayoutId::AvroPhonetic);
  EXPECT_EQ(merged.theme, ThemeId::Blue);
  EXPECT_FALSE(merged.hideLanguageIndicator);
}

SUBORNO_TEST(SettingsStore, ResolveRollbackAfterOwnSaveRevertsWhole) {
  // This process loaded revision 4, saved a candidate at revision 6, and
  // the caller now rolls back with Save(previousSettings) because profile
  // activation (or the indicator apply) failed after persisting. The
  // remembered snapshot at exactly the current revision/state proves the
  // intervening Save was our own, so the revert is written whole instead
  // of being merged away as a stale copy.
  const SettingsState previous;
  SettingsState candidate = previous;
  candidate.currentLayout = LayoutId::AvroPhonetic;
  candidate.imeEnabled = true;
  candidate.hideLanguageIndicator = false;

  const std::vector<SettingsSnapshot> snapshots = {
      {.state = previous, .revision = 4},
      {
          .state = candidate,
          .revision = 6,
          .savedByThisProcess = true,
      },
  };
  const SettingsState merged = ResolveSettingsMerge(snapshots, previous, candidate, 6);
  EXPECT_TRUE(SettingsStatesEqual(merged, previous));
}

SUBORNO_TEST(SettingsStore, ResolveStaleSaveAfterMerelyLoadingCurrentKeepsOtherProcess) {
  // Same shape as the rollback case, except the current state was saved
  // by another process and this process only Loaded it afterwards (the
  // snapshot cache is shared by every caller in the process: a
  // foreground/reload Load must not bless a stale caller's whole-state
  // write). The stale caller's own layout change applies; the other
  // process's theme/indicator changes survive.
  const SettingsState baseline;
  SettingsState current = baseline;
  current.theme = ThemeId::Blue;
  current.hideLanguageIndicator = false;
  SettingsState incoming = baseline;
  incoming.currentLayout = LayoutId::AvroPhonetic;

  const std::vector<SettingsSnapshot> snapshots = {
      {.state = baseline, .revision = 4},
      {
          .state = current,
          .revision = 6,
      },
  };
  const SettingsState merged = ResolveSettingsMerge(snapshots, incoming, current, 6);
  EXPECT_EQ(merged.currentLayout, LayoutId::AvroPhonetic);
  EXPECT_EQ(merged.theme, ThemeId::Blue);
  EXPECT_FALSE(merged.hideLanguageIndicator);
}

SUBORNO_TEST(SettingsStore, ResolveUnrelatedStateWrittenWhole) {
  SettingsState current;
  current.theme = ThemeId::Blue;
  SettingsState incoming;
  incoming.currentLayout = LayoutId::Probhat;
  incoming.theme = ThemeId::Silk;

  const SettingsState merged = ResolveSettingsMerge({}, incoming, current, 6);
  EXPECT_TRUE(SettingsStatesEqual(merged, incoming));
}

SUBORNO_TEST(SettingsStore, UnchangedSaveSkipsOnlyWhenStableAndPublished) {
  const SettingsState state;
  // Unchanged + stable published revision: skip, no revision churn.
  EXPECT_TRUE(ShouldSkipSettingsWrite(true, 6, state, state));
  // Legacy/fresh install with no revision value: must write once to
  // publish the revision (and the field values) even if state is defaults.
  EXPECT_FALSE(ShouldSkipSettingsWrite(false, 0, state, state));
  // Odd revision from a crashed writer: must rewrite to republish even.
  EXPECT_FALSE(ShouldSkipSettingsWrite(true, 7, state, state));
  // Any real change writes.
  SettingsState changed = state;
  changed.imeEnabled = false;
  EXPECT_FALSE(ShouldSkipSettingsWrite(true, 6, changed, state));
}

SUBORNO_TEST(SettingsStore, LearntChoicesParseSkipsCorruptRowsKeepsLegacyAndScoped) {
  const LearntChoicesMap parsed =
      ParseLearntChoicesTsv("layout=1:wifi\tওইফি\n"
                            "legacyraw\tলিগ্যাসি\r\n" // CRLF + legacy unscoped: kept verbatim
                            "no-tab-row\n"
                            "\tno-key\n"
                            "layout=3:wifi\t\n"
                            "layout=3:extra\tvalue\twith-tab\n" // extra tab: corrupt, skipped
                            "layout=1:wifi\tশেষ\n");            // duplicate key: last row wins
  EXPECT_EQ(parsed.size(), 2U);
  EXPECT_EQ(parsed.at("layout=1:wifi"), std::string("শেষ"));
  EXPECT_EQ(parsed.at("legacyraw"), std::string("লিগ্যাসি"));
}

SUBORNO_TEST(SettingsStore, LearntChoicesParseAndSerializeAreBounded) {
  // Oversized field is corrupt, not a reason to fail the whole store.
  const std::string oversized(kMaxLearntChoiceFieldBytes + 1, 'x');
  const LearntChoicesMap parsed =
      ParseLearntChoicesTsv("layout=1:a\tঠিক\nlayout=1:b\t" + oversized + "\n");
  EXPECT_EQ(parsed.size(), 1U);
  EXPECT_FALSE(IsPersistableLearntChoiceField(oversized));
  EXPECT_FALSE(IsPersistableLearntChoiceField("a\tb"));
  EXPECT_FALSE(IsPersistableLearntChoiceField(""));

  // Row cap: parsing keeps at most the cap, serialization caps
  // deterministically and always keeps the just-saved priority row.
  LearntChoicesMap big;
  for (std::size_t i = 0; i < kMaxLearntChoiceRows + 5; ++i) {
    big["layout=1:k" + std::to_string(i)] = "মান";
  }
  const std::string priority = "layout=1:k" + std::to_string(kMaxLearntChoiceRows + 4);
  const LearntChoicesMap bounded = BoundLearntChoices(big, priority);
  EXPECT_EQ(bounded.size(), kMaxLearntChoiceRows);
  EXPECT_TRUE(bounded.contains(priority));
  const std::string serialized = SerializeLearntChoicesTsv(big, priority);
  EXPECT_TRUE(serialized.size() <= kMaxLearntChoicesFileBytes);
  EXPECT_EQ(ParseLearntChoicesTsv(serialized).size(), kMaxLearntChoiceRows);
  EXPECT_TRUE(ParseLearntChoicesTsv(serialized).contains(priority));
}

SUBORNO_TEST(SettingsStore, LearntChoicesSerializeRoundTripSortedScopedKeys) {
  const LearntChoicesMap map{
      {"layout=3:wifi", "ওইফাই"},
      {"layout=1:wifi", "ওইফি"},
      {"bad\tkey", "বাদ"},
  };
  const std::string serialized = SerializeLearntChoicesTsv(map);
  // Sorted by storage key; the non-persistable row is dropped.
  EXPECT_EQ(serialized, std::string("layout=1:wifi\tওইফি\nlayout=3:wifi\tওইফাই\n"));
  EXPECT_TRUE(ParseLearntChoicesTsv(serialized) ==
              LearntChoicesMap({{"layout=1:wifi", "ওইফি"}, {"layout=3:wifi", "ওইফাই"}}));
}

SUBORNO_TEST(SettingsStore, RevisionCacheOnlySoundForStableUnchangedPublished) {
  // The ReloadSettings fast-path cache may remember only a revision that
  // was present, stable and unchanged across the Load it describes.
  EXPECT_TRUE(SettingsRevisionCacheIsSound(true, 8, true, 8));
  // Odd revision (writer mid-Save, or crashed there): caching it froze a
  // possibly torn snapshot forever, because the crashed writer leaves
  // that exact odd value in place and every later check matched.
  EXPECT_FALSE(SettingsRevisionCacheIsSound(true, 7, true, 7));
  EXPECT_FALSE(SettingsRevisionCacheIsSound(true, 7, true, 8));
  // A Save landing during the Load moved the revision: the snapshot may
  // mix states, so it must not be cached as proof of either revision.
  EXPECT_FALSE(SettingsRevisionCacheIsSound(true, 8, true, 10));
  EXPECT_FALSE(SettingsRevisionCacheIsSound(true, 8, true, 9));
  // Missing revision (fresh/legacy, not yet seeded): nothing to cache.
  EXPECT_FALSE(SettingsRevisionCacheIsSound(false, 0, false, 0));
  EXPECT_FALSE(SettingsRevisionCacheIsSound(false, 0, true, 2));
  EXPECT_FALSE(SettingsRevisionCacheIsSound(true, 8, false, 0));
}

SUBORNO_TEST(SettingsStore, ExternalLayoutModeWriteBreaksRevisionFastPath) {
  // CI 51693205779: CurrentLayout written directly (no revision bump)
  // while Chrome held Borno in memory; the revision match alone kept
  // the stale layout. Matching DWORDs may keep the fast path...
  EXPECT_TRUE(ExternalLayoutModeMatchesMemory(true, 1, true, 1, LayoutId::BornoPhonetic, true));
  // ...a directly-written Khipro (2) against Borno memory must not.
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(true, 2, true, 1, LayoutId::BornoPhonetic, true));
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(true, 3, true, 1, LayoutId::Khipro, true));
  // Direct mode-off write against mode-on memory must not fast-path.
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(true, 1, true, 0, LayoutId::BornoPhonetic, true));
  EXPECT_TRUE(ExternalLayoutModeMatchesMemory(true, 1, true, 0, LayoutId::BornoPhonetic, false));
  // Absent DWORDs mean Load returns defaults (Avro, mode on): they
  // match only memory already holding those defaults.
  EXPECT_TRUE(ExternalLayoutModeMatchesMemory(false, 0, false, 0, LayoutId::AvroPhonetic, true));
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(false, 0, false, 0, LayoutId::Khipro, true));
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(false, 0, false, 0, LayoutId::AvroPhonetic, false));
  // Saved Borno (1) migrates to Avro: raw 1 matches Avro memory so the
  // fast path survives until a later Save rewrites the value.
  EXPECT_TRUE(ExternalLayoutModeMatchesMemory(true, 1, true, 1, LayoutId::AvroPhonetic, true));
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(true, 1, true, 1, LayoutId::Khipro, true));
  // Unknown layout value never matches; full Load sanitizes it.
  EXPECT_FALSE(ExternalLayoutModeMatchesMemory(true, 99, true, 1, LayoutId::BornoPhonetic, true));
}

SUBORNO_TEST(SettingsStore, PendingChoicePacksOneTokenWithGeneration) {
  const PendingEnglishChoice choice{
      .processId = 4242,
      .tickLow = 100000,
      .generation = 7,
  };
  const auto words = PackPendingEnglishChoice(choice);
  const auto unpacked = UnpackPendingEnglishChoice(words);
  EXPECT_TRUE(unpacked == std::optional<PendingEnglishChoice>(choice));

  // Same pid and tick, next generation: a different token, so a
  // compare-and-swap clear of the older snapshot cannot remove it.
  const PendingEnglishChoice newer{.processId = 4242, .tickLow = 100000, .generation = 8};
  EXPECT_FALSE(newer == choice);
  EXPECT_TRUE(UnpackPendingEnglishChoice(PackPendingEnglishChoice(newer)) ==
              std::optional<PendingEnglishChoice>(newer));

  // Corrupt/foreign bytes and reserved-invalid tokens never read as a
  // live choice: bad checksum, zero pid, zero generation.
  auto corrupt = words;
  corrupt[1] ^= 1U;
  EXPECT_FALSE(UnpackPendingEnglishChoice(corrupt).has_value());
  const PendingEnglishChoice zeroPid{.processId = 0, .tickLow = 1, .generation = 1};
  const PendingEnglishChoice zeroGeneration{
      .processId = 1,
      .tickLow = 1,
      .generation = 0,
  };
  EXPECT_FALSE(UnpackPendingEnglishChoice(PackPendingEnglishChoice(zeroPid)).has_value());
  EXPECT_FALSE(UnpackPendingEnglishChoice(PackPendingEnglishChoice(zeroGeneration)).has_value());
  EXPECT_FALSE(IsValidPendingEnglishChoice(PendingEnglishChoice{}));
}

SUBORNO_TEST(SettingsStore, PendingChoiceGenerationAndAgeWrap) {
  // Generation starts at 1, increments, and skips the reserved 0 on wrap.
  EXPECT_EQ(NextPendingEnglishGeneration(0), 1U);
  EXPECT_EQ(NextPendingEnglishGeneration(41), 42U);
  EXPECT_EQ(NextPendingEnglishGeneration(0xFFFFFFFFU), 1U);

  // Age is exact across the 32-bit tick wrap (pending window is seconds).
  const PendingEnglishChoice choice{.processId = 9, .tickLow = 0xFFFFFF00U, .generation = 3};
  EXPECT_EQ(PendingEnglishAgeMs(choice, 0xFFFFFF00U + 1500U), 1500U);
  EXPECT_EQ(PendingEnglishAgeMs(choice, 1244U), 1500U); // wrapped past 2^32
  EXPECT_EQ(PendingEnglishAgeMs(choice, choice.tickLow), 0U);
}

SUBORNO_TEST(SettingsStore, TargetReadyTokenPacksPidTidGeneration) {
  const TargetReadyToken token{
      .processId = 4242,
      .threadId = 777,
      .tickLow = 100000,
      .generation = 7,
  };
  const auto words = PackTargetReadyToken(token);
  EXPECT_TRUE(UnpackTargetReadyToken(words) == std::optional<TargetReadyToken>(token));

  // Ready means exactly this process AND this thread finished
  // ActivateEx: same pid on another thread (Chrome-style multi-thread
  // host) or the same tid recycled by another process is not proof.
  EXPECT_TRUE(IsTargetReady(token, 4242, 777));
  EXPECT_FALSE(IsTargetReady(token, 4242, 778));
  EXPECT_FALSE(IsTargetReady(token, 4243, 777));
  EXPECT_FALSE(IsTargetReady(token, 0, 0));

  // Corrupt/foreign bytes and reserved-invalid tokens never read as
  // ready: bad checksum, zero pid, zero tid, zero generation.
  auto corrupt = words;
  corrupt[1] ^= 1U;
  EXPECT_FALSE(UnpackTargetReadyToken(corrupt).has_value());
  const TargetReadyToken zeroPid{.processId = 0, .threadId = 1, .tickLow = 1, .generation = 1};
  const TargetReadyToken zeroTid{.processId = 1, .threadId = 0, .tickLow = 1, .generation = 1};
  const TargetReadyToken zeroGeneration{
      .processId = 1,
      .threadId = 1,
      .tickLow = 1,
      .generation = 0,
  };
  EXPECT_FALSE(UnpackTargetReadyToken(PackTargetReadyToken(zeroPid)).has_value());
  EXPECT_FALSE(UnpackTargetReadyToken(PackTargetReadyToken(zeroTid)).has_value());
  EXPECT_FALSE(UnpackTargetReadyToken(PackTargetReadyToken(zeroGeneration)).has_value());
  EXPECT_FALSE(IsValidTargetReadyToken(TargetReadyToken{}));
  EXPECT_FALSE(IsTargetReady(TargetReadyToken{}, 4242, 777));
}

SUBORNO_TEST(SettingsStore, TargetReadyGenerationWrapsPastReservedZero) {
  EXPECT_EQ(NextTargetReadyGeneration(0), 1U);
  EXPECT_EQ(NextTargetReadyGeneration(41), 42U);
  EXPECT_EQ(NextTargetReadyGeneration(0xFFFFFFFFU), 1U);
  // Successive activations of the same thread are distinct tokens, so
  // a compare-and-swap clear from an older Deactivate cannot erase
  // the newer activation's ready proof.
  const TargetReadyToken first{.processId = 9, .threadId = 9, .tickLow = 500, .generation = 3};
  const TargetReadyToken second{
      .processId = 9,
      .threadId = 9,
      .tickLow = 500,
      .generation = NextTargetReadyGeneration(3),
  };
  EXPECT_FALSE(first == second);
}
