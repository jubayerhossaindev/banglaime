// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
#include "Dictionary.h"
#include "ImeEngine.h"
#include "SuggestionEngine.h"
#include "Types.h"
#include "test_framework.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <vector>

using namespace suborno::engine;

namespace {

// Per-keystroke latency budget for the [PERF] tests below. ASan/UBSan
// instrumentation inflates every instrumented call by roughly an order of
// magnitude, so under a sanitizer build the normal 0.5 ms budget would
// measure sanitizer overhead, not an engine regression. Relax it 10x
// there -- still tight enough to catch a pathological slowdown -- while
// the normal build keeps the strict budget. SUBORNO_SANITIZERS_ENABLED
// comes from tests/CMakeLists.txt (sanitizer and libFuzzer configurations);
// __SANITIZE_ADDRESS__ also covers builds instrumented through global
// compiler flags. (__has_feature is deliberately not used: GCC does not
// provide it as a function-like macro, so it breaks the #if there.)
#if defined(SUBORNO_SANITIZERS_ENABLED) || defined(__SANITIZE_ADDRESS__)
constexpr double kPerfBudgetUs = 5000.0;
#else
constexpr double kPerfBudgetUs = 500.0;
#endif

} // namespace

SUBORNO_TEST(ImeEngine, CompositionLifecycleAndBackspace) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));

  const auto u1 = ime.ProcessChar('a');
  EXPECT_TRUE(u1.composing);
  EXPECT_EQ(u1.composedUtf8, "আ");

  const auto u2 = ime.ProcessChar('m');
  const auto u3 = ime.ProcessChar('i');
  EXPECT_EQ(u3.composedUtf8, "আমি");

  const auto ub = ime.ProcessBackspace();
  EXPECT_TRUE(ub.composing);
  EXPECT_EQ(ub.composedUtf8, "আম");

  const auto uc = ime.ProcessCommit();
  EXPECT_FALSE(uc.composing);
  EXPECT_EQ(uc.committedUtf8, "আম");
  EXPECT_FALSE(ime.IsComposing());
}

SUBORNO_TEST(ImeEngine, SafeSwitchingAndCtrlAltBToggleWithoutTextLoss) {
  ImeEngine ime;
  ime.ProcessChar('a');
  ime.ProcessChar('m');
  ime.ProcessChar('i');
  EXPECT_TRUE(ime.IsComposing());

  // Switching layout via Ctrl+Alt+B / cycling commits active composition safely
  const auto sw = ime.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_EQ(sw.committedUtf8, "আমি");
  EXPECT_FALSE(ime.IsComposing());
  EXPECT_EQ(ime.GetSettings().currentLayout, LayoutId::AvroPhonetic);

  // Toggle IME off commits active composition and passes subsequent chars through
  ime.ProcessChar('b');
  ime.ProcessChar('a');
  ime.ProcessChar('n');
  ime.ProcessChar('g');
  ime.ProcessChar('l');
  ime.ProcessChar('a');
  const auto togOff = ime.ToggleImeEnabled();
  EXPECT_EQ(togOff.committedUtf8, "বাংলা");
  EXPECT_FALSE(ime.GetSettings().imeEnabled);

  const auto passthrough = ime.ProcessChar('h');
  EXPECT_FALSE(passthrough.handled);

  // Toggle back on
  ime.ToggleImeEnabled();
  EXPECT_TRUE(ime.GetSettings().imeEnabled);
}

SUBORNO_TEST(ImeEngine, SwitchToLayoutRejectsUnknownLayout) {
  ImeEngine ime;
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  ime.ProcessChar('a');
  ime.ProcessChar('m');
  ime.ProcessChar('i');
  EXPECT_TRUE(ime.IsComposing());

  // 0 and 4 are retired numbers, 7/99/255 were never layouts. None may
  // become the current layout, and rejecting one must not commit or drop
  // the composition in progress.
  for (const int raw : {0, 4, 7, 99, 255}) {
    const auto rejected = ime.SwitchToLayout(
        static_cast<LayoutId>(raw)); // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
    EXPECT_FALSE(rejected.handled);
    EXPECT_TRUE(rejected.committedUtf8.empty());
    EXPECT_TRUE(rejected.composing);
    EXPECT_EQ(ime.GetSettings().currentLayout, LayoutId::BornoPhonetic);
    EXPECT_TRUE(ime.IsComposing());
    EXPECT_EQ(ime.RawKeys(), "ami");
  }

  // The preserved composition still commits on the next valid switch.
  const auto sw = ime.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_TRUE(sw.handled);
  EXPECT_EQ(sw.committedUtf8, "আমি");
  EXPECT_EQ(ime.GetSettings().currentLayout, LayoutId::AvroPhonetic);
  EXPECT_FALSE(ime.IsComposing());

  // A known layout outside the cycle list is an explicit choice: it
  // switches and is enabled, so currentLayout stays in enabledLayouts
  // (the invariant ClampSettings enforces on save/load).
  SettingsState st;
  st.currentLayout = LayoutId::BornoPhonetic;
  st.enabledLayouts = {LayoutId::BornoPhonetic};
  ime.SetSettings(st);
  const auto explicitSwitch = ime.SwitchToLayout(LayoutId::Probhat);
  EXPECT_TRUE(explicitSwitch.handled);
  EXPECT_EQ(ime.GetSettings().currentLayout, LayoutId::Probhat);
  EXPECT_EQ(ime.GetSettings().enabledLayouts.size(), 2U);
  EXPECT_EQ(ime.GetSettings().enabledLayouts[1], LayoutId::Probhat);
}

SUBORNO_TEST(ImeEngine, CandidateGenerationAndSelection) {
  ImeEngine ime;
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));

  for (const char c : std::string("wifi")) {
    ime.ProcessChar(c);
  }
  const auto cands = ime.BuildCandidates();
  EXPECT_TRUE(cands.size() >= 3);
  EXPECT_EQ(cands[0], "ওয়াইফাই"); // Auto-correct primary
  EXPECT_EQ(cands[1], "ওইফি");    // Direct phonetic
  EXPECT_EQ(cands[2], "wifi");    // Raw ASCII

  const auto sel = ime.SelectCandidate(1);
  EXPECT_EQ(sel.committedUtf8, "ওইফি");
  EXPECT_FALSE(ime.IsComposing());
}

SUBORNO_TEST(ImeEngine, SettingsChangeDoesNotReinterpretActiveComposition) {
  // Layout: "ami" typed as Borno phonetic keeps meaning আমি even when a
  // settings reload (Top Bar / Settings window / registry watcher) makes
  // National current mid-composition. The new layout applies to the
  // *next* composition only, as the TSF settings-watcher comment states.
  ImeEngine ime;
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  for (const char c : std::string("ami")) {
    ime.ProcessChar(c);
  }
  EXPECT_EQ(ime.BuildCandidates().front(), "আমি");
  SettingsState changed = ime.GetSettings();
  changed.currentLayout = LayoutId::National;
  ime.SetSettings(changed);
  EXPECT_EQ(ime.GetSettings().currentLayout, LayoutId::National);
  EXPECT_EQ(ime.BuildCandidates().front(), "আমি");
  const auto committed = ime.ProcessCommit();
  EXPECT_EQ(committed.committedUtf8, "আমি");
  // The next composition does use the new layout.
  for (const char c : std::string("ami")) {
    ime.ProcessChar(c);
  }
  EXPECT_EQ(ime.BuildCandidates().front(), ime.ConvertString("ami", true));
  EXPECT_TRUE(ime.BuildCandidates().front() != "আমি");
  ime.ProcessCancel();

  // Typing style: National Traditional "dj" is কি; flipping to Normal
  // mid-composition (where the same keys read িক) must not rewrite it.
  SettingsState national;
  national.currentLayout = LayoutId::National;
  national.typingStyle = TypingStyle::Traditional;
  ime.SetSettings(national);
  ime.ProcessChar('d');
  const auto traditional = ime.ProcessChar('j');
  EXPECT_EQ(traditional.composedUtf8, "কি");
  national.typingStyle = TypingStyle::Normal;
  ime.SetSettings(national);
  EXPECT_EQ(ime.BuildCandidates().front(), "কি");
  EXPECT_EQ(ime.ProcessCommit().committedUtf8, "কি");

  // Phonetic auto-correct: turning it off mid-composition must not drop
  // the displayed auto-correct primary for the word already typed.
  ImeEngine phonetic;
  phonetic.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(
      phonetic.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  for (const char c : std::string("wifi")) {
    phonetic.ProcessChar(c);
  }
  EXPECT_EQ(phonetic.BuildCandidates().front(), "ওয়াইফাই");
  SettingsState noAutoCorrect = phonetic.GetSettings();
  noAutoCorrect.phoneticAutoCorrect = false;
  phonetic.SetSettings(noAutoCorrect);
  EXPECT_EQ(phonetic.BuildCandidates().front(), "ওয়াইফাই");
  EXPECT_EQ(phonetic.ProcessCommit().committedUtf8, "ওয়াইফাই");

  // A candidate picked after a mid-composition layout change is learnt
  // under the layout the keys were typed in, not the new one.
  ImeEngine learnt;
  learnt.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(
      learnt.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  for (const char c : std::string("wifi")) {
    learnt.ProcessChar(c);
  }
  SettingsState avro = learnt.GetSettings();
  avro.currentLayout = LayoutId::AvroPhonetic;
  learnt.SetSettings(avro);
  const auto picked = learnt.SelectCandidate(1);
  EXPECT_EQ(picked.committedUtf8, "ওইফি");
  EXPECT_TRUE(
      learnt.LearntChoices().contains(LearntChoiceStorageKey(LayoutId::BornoPhonetic, "wifi")));
  EXPECT_FALSE(
      learnt.LearntChoices().contains(LearntChoiceStorageKey(LayoutId::AvroPhonetic, "wifi")));
}

SUBORNO_TEST(ImeEngine, SelectCandidateOutOfRangeIsNoOp) {
  ImeEngine ime;
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  for (const char c : std::string("wifi")) {
    ime.ProcessChar(c);
  }
  const auto candidates = ime.BuildCandidates();
  EXPECT_EQ(candidates.size(), 3U);

  // Boundary, far-past-the-end and wrapped-around indices alike: no
  // silent primary commit, no learnt choice, composition untouched.
  for (const std::size_t index :
       {candidates.size(), candidates.size() + 1, std::size_t{99}, static_cast<std::size_t>(-1)}) {
    const auto rejected = ime.SelectCandidate(index);
    EXPECT_FALSE(rejected.handled);
    EXPECT_TRUE(rejected.committedUtf8.empty());
    EXPECT_TRUE(rejected.composing);
    EXPECT_EQ(rejected.composedUtf8, candidates.front());
    EXPECT_EQ(rejected.candidatesUtf8, candidates);
    EXPECT_TRUE(ime.IsComposing());
    EXPECT_EQ(ime.RawKeys(), "wifi");
    EXPECT_TRUE(ime.LearntChoices().empty());
    EXPECT_TRUE(ime.LastCommittedWord().empty());
  }

  // A valid index afterwards still selects and learns exactly as before.
  const auto picked = ime.SelectCandidate(1);
  EXPECT_TRUE(picked.handled);
  EXPECT_EQ(picked.committedUtf8, "ওইফি");
  EXPECT_FALSE(ime.IsComposing());
  EXPECT_EQ(ime.LearntChoices().at(LearntChoiceStorageKey(LayoutId::BornoPhonetic, "wifi")),
            "ওইফি");

  // No composition at all: still a plain no-op.
  const auto idle = ime.SelectCandidate(0);
  EXPECT_FALSE(idle.handled);
  EXPECT_TRUE(idle.committedUtf8.empty());
}

SUBORNO_TEST(ImeEngine, SwitchToggleCycleCommitDisplayedLearntCandidate) {
  // The learnt choice is what the candidate window displays first for
  // "wifi" (ওইফি), ahead of the auto-correct primary (ওয়াইফাই).
  // Ending the composition by switching layout, toggling the IME or
  // cycling layouts must commit that displayed candidate, exactly like
  // ProcessCommit does -- never silently substitute the primary.
  const auto typeLearntWifi = [](ImeEngine &ime) {
    ime.SwitchToLayout(LayoutId::BornoPhonetic);
    EXPECT_TRUE(
        ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
    for (const char c : std::string("wifi")) {
      ime.ProcessChar(c);
    }
    EXPECT_EQ(ime.SelectCandidate(1).committedUtf8, "ওইফি");
    for (const char c : std::string("wifi")) {
      ime.ProcessChar(c);
    }
    EXPECT_EQ(ime.BuildCandidates().front(), "ওইফি");
    EXPECT_EQ(ime.ConvertString("wifi", true), "ওয়াইফাই");
  };

  ImeEngine switched;
  typeLearntWifi(switched);
  const auto sw = switched.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_TRUE(sw.handled);
  EXPECT_EQ(sw.committedUtf8, "ওইফি");
  EXPECT_EQ(switched.LastCommittedWord(), "ওইফি");
  EXPECT_FALSE(switched.IsComposing());
  EXPECT_EQ(switched.GetSettings().currentLayout, LayoutId::AvroPhonetic);

  ImeEngine toggled;
  typeLearntWifi(toggled);
  const auto tog = toggled.ToggleImeEnabled();
  EXPECT_TRUE(tog.handled);
  EXPECT_EQ(tog.committedUtf8, "ওইফি");
  EXPECT_EQ(toggled.LastCommittedWord(), "ওইফি");
  EXPECT_FALSE(toggled.IsComposing());
  EXPECT_FALSE(toggled.GetSettings().imeEnabled);

  ImeEngine cycled;
  typeLearntWifi(cycled);
  const auto cyc = cycled.CycleEnabledLayout();
  EXPECT_TRUE(cyc.handled);
  EXPECT_EQ(cyc.committedUtf8, "ওইফি");
  EXPECT_EQ(cycled.LastCommittedWord(), "ওইফি");
  EXPECT_FALSE(cycled.IsComposing());
  EXPECT_EQ(cycled.GetSettings().currentLayout, LayoutId::AvroPhonetic);

  // Same guarantee when a settings reload moved the current layout
  // mid-composition: the snapshot's displayed learnt candidate is
  // still the text the switch commits.
  ImeEngine reloaded;
  typeLearntWifi(reloaded);
  SettingsState changed = reloaded.GetSettings();
  changed.currentLayout = LayoutId::National;
  reloaded.SetSettings(changed);
  EXPECT_EQ(reloaded.BuildCandidates().front(), "ওইফি");
  const auto afterReload = reloaded.SwitchToLayout(LayoutId::Probhat);
  EXPECT_TRUE(afterReload.handled);
  EXPECT_EQ(afterReload.committedUtf8, "ওইফি");
  EXPECT_EQ(reloaded.GetSettings().currentLayout, LayoutId::Probhat);
}

SUBORNO_TEST(ImeEngine, PerformanceMeasurement) {
  ImeEngine ime;
  const auto tDict0 = std::chrono::steady_clock::now();
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));
  const auto tDict1 = std::chrono::steady_clock::now();
  const auto loadUs =
      std::chrono::duration_cast<std::chrono::microseconds>(tDict1 - tDict0).count();

  constexpr int kIterations = 2000;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < kIterations; ++i) {
    ime.ConvertString("bangladesh");
  }
  const auto t1 = std::chrono::steady_clock::now();
  const auto convUs = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
  const double avgUs = static_cast<double>(convUs) / kIterations;

  std::cout << "[PERF] AssetLoad(autocorrect.tsv+bn-khipro.mim)=" << loadUs
            << "us, AvgWordTransliteration=" << avgUs << "us (" << kIterations << " runs)\n";
  EXPECT_TRUE(avgUs < kPerfBudgetUs); // 0.5 ms/keystroke; relaxed under sanitizers
}

SUBORNO_TEST(ImeEngine, CandidateChoiceLearningAndNextWordPrediction) {
  ImeEngine ime;
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));

  // Type 'wifi' and pick secondary direct transliteration ('ওইফি')
  for (const char c : std::string("wifi")) {
    ime.ProcessChar(c);
  }
  const auto sel = ime.SelectCandidate(1);
  EXPECT_EQ(sel.committedUtf8, "ওইফি");

  // Re-typing 'wifi' should now promote the learnt candidate 'ওইফি' first
  for (const char c : std::string("wifi")) {
    ime.ProcessChar(c);
  }
  const auto promoted = ime.BuildCandidates();
  EXPECT_TRUE(!promoted.empty());
  EXPECT_EQ(promoted[0], "ওইফি");

  // Clearing candidate choices restores default dictionary primary first
  ime.ClearCandidateChoices();
  const auto resetCands = ime.BuildCandidates();
  EXPECT_EQ(resetCands[0], "ওয়াইফাই");
  ime.ProcessCancel();

  // Next-word predictions
  const auto bigrams = ime.PredictNextWords("আমি");
  EXPECT_TRUE(!bigrams.empty());
  ime.ClearLearntWords();
  EXPECT_EQ(ime.LastCommittedWord(), "");
}

SUBORNO_TEST(ImeEngine, PruneLearntChoicesConflictingWithDictionary) {
  ImeEngine ime;
  // Borno is no longer offered, but its engine code stays; select it
  // explicitly so the legacy-row binding below still covers layout 1.
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  ime.Dictionary().SetEntry("zqvrule", "পরীক্ষা-সংশোধিত");
  // The same raw keys learnt in both phonetic layouts and in a fixed
  // layout, plus a legacy unscoped row (bound to Borno at load). The
  // dictionary only feeds the phonetic layouts, so exactly the two
  // phonetic rows are pruned, returned as scoped storage keys for
  // persistence to delete; the fixed layout's choice survives.
  ime.SetLearntChoices({
      {"layout=1:zqvrule", "পরীক্ষা"},
      {"layout=3:zqvrule", "পরীক্ষা"},
      {"layout=5:zqvrule", "পরীক্ষা"},
      {"otherkey", "অন্য"},
  });
  auto removed = ime.PruneLearntChoicesConflictingWithDictionary();
  std::ranges::sort(removed);
  EXPECT_EQ(removed.size(), 2U);
  EXPECT_EQ(removed[0], "layout=1:zqvrule");
  EXPECT_EQ(removed[1], "layout=3:zqvrule");
  EXPECT_TRUE(ime.LearntChoices().contains("layout=5:zqvrule"));
  EXPECT_TRUE(ime.LearntChoices().contains("layout=1:otherkey"));
  for (const char c : std::string("zqvrule")) {
    ime.ProcessChar(c);
  }
  const auto cands = ime.BuildCandidates();
  EXPECT_TRUE(!cands.empty());
  EXPECT_EQ(cands[0], "পরীক্ষা-সংশোধিত");
  ime.ProcessCancel();

  ime.SwitchToLayout(LayoutId::National);
  for (const char c : std::string("zqvrule")) {
    ime.ProcessChar(c);
  }
  EXPECT_EQ(ime.BuildCandidates()[0], "পরীক্ষা");
  ime.ProcessCancel();
}

SUBORNO_TEST(ImeEngine, LearntChoiceIsolatedPerLayout) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  const auto typeWifi = [&ime] {
    for (const char c : std::string("wifi")) {
      ime.ProcessChar(c);
    }
    return ime.BuildCandidates();
  };

  // Learn 'wifi' -> direct transliteration in Borno (engine-only now,
  // selected explicitly; the offered default is Avro).
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_EQ(ime.GetSettings().currentLayout, LayoutId::BornoPhonetic);
  typeWifi();
  EXPECT_EQ(ime.SelectCandidate(1).committedUtf8, "ওইফি");
  EXPECT_TRUE(typeWifi()[0] == "ওইফি");
  ime.ProcessCancel();
  // Recorded under a layout-scoped storage key, never the raw keys.
  EXPECT_TRUE(ime.LearntChoices().contains("layout=1:wifi"));
  EXPECT_FALSE(ime.LearntChoices().contains("wifi"));

  // The Borno choice must not leak into Avro: Avro keeps its own primary first.
  ime.SwitchToLayout(LayoutId::AvroPhonetic);
  const auto avroCands = typeWifi();
  EXPECT_EQ(avroCands[0], ime.ConvertString("wifi"));
  EXPECT_TRUE(avroCands[0] != "ওইফি");
  ime.ProcessCancel();

  // Nor into a fixed layout, where the same raw keys are unrelated text.
  ime.SwitchToLayout(LayoutId::National);
  const auto nationalCands = typeWifi();
  EXPECT_EQ(nationalCands[0], ime.ConvertString("wifi"));
  EXPECT_TRUE(std::ranges::find(nationalCands, "ওইফি") == nationalCands.end());
  ime.ProcessCancel();

  // Learning a different choice for the same keys in Avro leaves Borno
  // untouched, and each layout still promotes only its own choice.
  ime.SwitchToLayout(LayoutId::AvroPhonetic);
  const auto avroAgain = typeWifi();
  const auto rawIt = std::ranges::find(avroAgain, "wifi");
  EXPECT_TRUE(rawIt != avroAgain.end());
  EXPECT_EQ(ime.SelectCandidate(static_cast<std::size_t>(rawIt - avroAgain.begin())).committedUtf8,
            "wifi");
  EXPECT_TRUE(typeWifi()[0] == "wifi");
  ime.ProcessCancel();
  EXPECT_EQ(ime.LearntChoices().size(), 2U);
  EXPECT_TRUE(ime.LearntChoices().contains("layout=3:wifi"));

  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(typeWifi()[0] == "ওইফি");
  ime.ProcessCancel();
}

SUBORNO_TEST(ImeEngine, LearntChoiceKeysRoundTripScopedAndLegacyBindsToLoadLayout) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  const auto typeWifi = [&ime] {
    for (const char c : std::string("wifi")) {
      ime.ProcessChar(c);
    }
    return ime.BuildCandidates();
  };

  // Legacy unscoped keys bind to the layout active at load (Borno here,
  // selected explicitly; Borno code stays, it is just not offered).
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  ime.SetLearntChoices({{"wifi", "ওইফি"}});
  EXPECT_TRUE(ime.LearntChoices().contains("layout=1:wifi"));
  EXPECT_TRUE(typeWifi()[0] == "ওইফি");
  ime.ProcessCancel();
  ime.SwitchToLayout(LayoutId::AvroPhonetic);
  EXPECT_TRUE(typeWifi()[0] != "ওইফি");
  ime.ProcessCancel();

  // ...while scoped keys from LearntChoices() keep their layout even when
  // loaded into an engine whose current layout is a different one. This
  // is the persistence round trip: store LearntChoices() verbatim, load
  // them back with SetLearntChoices().
  const auto saved = ime.LearntChoices();
  ImeEngine restored;
  EXPECT_TRUE(
      restored.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  restored.SwitchToLayout(LayoutId::AvroPhonetic);
  restored.SetLearntChoices(saved);
  for (const char c : std::string("wifi")) {
    restored.ProcessChar(c);
  }
  EXPECT_TRUE(restored.BuildCandidates()[0] != "ওইফি");
  restored.ProcessCancel();
  restored.SwitchToLayout(LayoutId::BornoPhonetic);
  for (const char c : std::string("wifi")) {
    restored.ProcessChar(c);
  }
  EXPECT_TRUE(restored.BuildCandidates()[0] == "ওইফি");
  restored.ProcessCancel();

  // An explicit legacy binding layout wins over the engine's current
  // layout: the TSF layer loads choices before settings, so it passes
  // the layout the activation will start in.
  ImeEngine bound;
  EXPECT_TRUE(
      bound.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  EXPECT_EQ(bound.GetSettings().currentLayout, LayoutId::AvroPhonetic);
  bound.SetLearntChoices({{"wifi", "ওইফি"}}, LayoutId::Khipro);
  EXPECT_TRUE(bound.LearntChoices().contains("layout=2:wifi"));
  for (const char c : std::string("wifi")) {
    bound.ProcessChar(c);
  }
  EXPECT_TRUE(bound.BuildCandidates()[0] != "ওইফি");
  bound.ProcessCancel();
  bound.SwitchToLayout(LayoutId::Khipro);
  for (const char c : std::string("wifi")) {
    bound.ProcessChar(c);
  }
  EXPECT_TRUE(bound.BuildCandidates()[0] == "ওইফি");
  bound.ProcessCancel();

  // A scoped row beats a legacy row bound to the same layout and keys,
  // regardless of hash iteration order, and non-canonical scoped keys
  // are canonicalised to the one spelling persistence writes.
  ImeEngine precedence;
  precedence.SetLearntChoices({
      {"wifi", "legacy-choice"},
      {"layout=03:wifi", "scoped-choice"},
  });
  EXPECT_EQ(precedence.LearntChoices().size(), 1U);
  EXPECT_EQ(precedence.LearntChoices().at("layout=3:wifi"), "scoped-choice");
}

SUBORNO_TEST(ImeEngine, LearntChoiceStorageKeyBuildAndParse) {
  for (const LayoutId layout : {
           LayoutId::BornoPhonetic,
           LayoutId::Khipro,
           LayoutId::AvroPhonetic,
           LayoutId::National,
           LayoutId::Probhat,
       }) {
    const std::string key = LearntChoiceStorageKey(layout, "wifi");
    const auto parts = ParseLearntChoiceStorageKey(key);
    EXPECT_TRUE(parts.has_value() && parts->layout == layout && parts->rawKeys == "wifi");
  }
  EXPECT_EQ(LearntChoiceStorageKey(LayoutId::BornoPhonetic, "wifi"), "layout=1:wifi");
  // Raw keys may themselves contain the separator spelling; only the
  // first colon splits layout from raw keys.
  const auto nested = ParseLearntChoiceStorageKey("layout=3:layout=1:wifi");
  EXPECT_TRUE(nested.has_value() && nested->layout == LayoutId::AvroPhonetic &&
              nested->rawKeys == "layout=1:wifi");

  // Legacy unscoped keys and scoped-looking keys naming a retired or
  // unknown layout are not storage keys.
  for (const std::string_view bad : {
           "wifi",
           "",
           "layout=:wifi",
           "layout=1:",
           "layout=x:wifi",
           "layout=0:wifi",
           "layout=4:wifi",
           "layout=99:wifi",
           "layout=999999999999:wifi",
           "layout=1wifi",
       }) {
    EXPECT_FALSE(ParseLearntChoiceStorageKey(bad).has_value());
  }
}

SUBORNO_TEST(ImeEngine, UiSettingsClampingAndHelpers) {
  SettingsState st;
  st.idleOpacityPercent = 2;
  st.idleTimeSeconds = 999;
  constexpr auto invalidLayout =
      static_cast<LayoutId>(99); // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
  constexpr auto invalidStyle =
      static_cast<TypingStyle>(99); // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
  constexpr auto invalidTheme =
      static_cast<ThemeId>(99); // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
  st.currentLayout = invalidLayout;
  st.typingStyle = invalidStyle;
  st.enabledLayouts = {
      invalidLayout,
      LayoutId::National,
      LayoutId::National,
  };
  st.theme = invalidTheme;
  ClampSettings(st);

  EXPECT_EQ(st.idleOpacityPercent, 10);
  EXPECT_EQ(st.idleTimeSeconds, 60);
  EXPECT_EQ(st.enabledLayouts.size(), 1U);
  EXPECT_EQ(st.enabledLayouts[0], LayoutId::National);
  EXPECT_EQ(st.currentLayout, LayoutId::National);
  EXPECT_EQ(st.typingStyle, TypingStyle::Normal);
  EXPECT_EQ(st.theme, ThemeId::Default);

  EXPECT_EQ(std::string(ThemeDisplayName(ThemeId::Air)), "Dark");
  EXPECT_EQ(std::string(ThemeDisplayName(ThemeId::Green)), "Green");
  EXPECT_EQ(std::string(ShortcutDisplayName(LayoutShortcut::F10)), "F10 (Default)");
  EXPECT_EQ(std::string(ShortcutDisplayName(LayoutShortcut::CtrlSpace)), "Ctrl + Space");
  EXPECT_EQ(std::string(MapAsciiDigitToBanglaUtf8('5')), "৫");
  EXPECT_EQ(MapAsciiDigitToBanglaUtf8('x'), nullptr);
}

SUBORNO_TEST(AutoCorrectDictionary, StrictJsonEscapingAndValidation) {
  AutoCorrectDictionary dictionary;
  const std::string validJson =
      R"json({"quote":"a\"b","backslash":"a\\b","controls":"line\nbreak\tend","bangla":"\u09AC\u09BE\u0982\u09B2\u09BE"})json";
  EXPECT_TRUE(dictionary.LoadFromJsonString(validJson));

  std::string value;
  EXPECT_TRUE(dictionary.Lookup("quote", value));
  EXPECT_EQ(value, "a\"b");
  EXPECT_TRUE(dictionary.Lookup("backslash", value));
  EXPECT_EQ(value, "a\\b");
  EXPECT_TRUE(dictionary.Lookup("controls", value));
  EXPECT_EQ(value, "line\nbreak\tend");
  EXPECT_TRUE(dictionary.Lookup("bangla", value));
  EXPECT_EQ(value, "বাংলা");

  EXPECT_FALSE(dictionary.LoadFromJsonString(R"json({"broken":"bad\q"})json"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"json({"valid":"value"} trailing)json"));
  // Invalid reloads must not discard the last valid dictionary.
  EXPECT_TRUE(dictionary.Lookup("bangla", value));
  EXPECT_EQ(value, "বাংলা");

  // Older releases could persist duplicate custom-rule keys. Keep their
  // deterministic last-value-wins read behavior for user-data compatibility.
  AutoCorrectDictionary legacyDictionary;
  EXPECT_TRUE(
      legacyDictionary.LoadFromJsonString(R"json({"duplicate":"one","duplicate":"two"})json"));
  EXPECT_TRUE(legacyDictionary.Lookup("duplicate", value));
  EXPECT_EQ(value, "two");
  const auto snapshot = dictionary.SnapshotEntries();
  EXPECT_EQ(snapshot.size(), 4U);
  EXPECT_EQ(snapshot.at("quote"), "a\"b");
}

SUBORNO_TEST(ImeEngine, DictionaryPrefixCandidatesRankingCapAndRawLast) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));

  for (const char c : std::string("wi")) {
    ime.ProcessChar(c);
  }
  const auto cands = ime.BuildCandidates();
  // Exact conversion first, dictionary prefix completions next, raw last.
  EXPECT_EQ(cands.size(), std::size_t{6}); // default candidateCount
  EXPECT_EQ(cands[0], ime.ConvertString("wi", true));
  // Own-authored list (docs/AUTOCORRECT_WORDLIST.md): "wi" completions
  // are win/wifi/windows/wikipedia, shortest first.
  EXPECT_EQ(cands[1], "উইন");     // "win" completion
  EXPECT_EQ(cands[2], "ওয়াইফাই"); // "wifi" completion
  EXPECT_EQ(cands.back(), "wi");
  for (std::size_t i = 0; i < cands.size(); ++i) {
    for (std::size_t j = i + 1; j < cands.size(); ++j) {
      EXPECT_TRUE(cands[i] != cands[j]); // no duplicates
    }
  }

  // Number-key range: a prefix completion commits the full completed
  // word, and the sixth candidate (raw) is selectable. Clear the
  // learnt choice each selection records before re-typing.
  const auto prefixSel = ime.SelectCandidate(1);
  EXPECT_EQ(prefixSel.committedUtf8, "উইন");
  ime.ClearCandidateChoices();
  for (const char c : std::string("wi")) {
    ime.ProcessChar(c);
  }
  const auto rawSel = ime.SelectCandidate(5);
  EXPECT_EQ(rawSel.committedUtf8, "wi");
}

SUBORNO_TEST(ImeEngine, LearntChoiceOutranksPrefixCandidates) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  ime.SetLearntChoices({{"wi", "শেখা-পছন্দ"}});
  for (const char c : std::string("wi")) {
    ime.ProcessChar(c);
  }
  const auto cands = ime.BuildCandidates();
  EXPECT_EQ(cands.size(), std::size_t{6}); // default candidateCount
  EXPECT_EQ(cands[0], "শেখা-পছন্দ");
  EXPECT_EQ(cands.back(), "wi");
}

SUBORNO_TEST(ImeEngine, PrefixCandidatesDeduplicatedAgainstExactAndEachOther) {
  ImeEngine ime;
  // Exact rule and two completions all produce the same word; only one
  // copy may appear, and the remaining completion fills the next slot.
  ime.Dictionary().SetEntry("ab", "এক");
  ime.Dictionary().SetEntry("abx", "এক");
  ime.Dictionary().SetEntry("aby", "এক");
  ime.Dictionary().SetEntry("abz", "দুই");
  for (const char c : std::string("ab")) {
    ime.ProcessChar(c);
  }
  const auto cands = ime.BuildCandidates();
  // [exact, direct phonetic, surviving completion, raw]
  EXPECT_EQ(cands.size(), 4U);
  EXPECT_EQ(cands[0], "এক");
  EXPECT_EQ(cands[2], "দুই");
  EXPECT_EQ(cands.back(), "ab");
  for (std::size_t i = 0; i < cands.size(); ++i) {
    for (std::size_t j = i + 1; j < cands.size(); ++j) {
      EXPECT_TRUE(cands[i] != cands[j]);
    }
  }
}

SUBORNO_TEST(ImeEngine, NoPrefixCandidatesWhenInapplicable) {
  ImeEngine ime;
  ime.SwitchToLayout(LayoutId::BornoPhonetic);
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));

  // A single typed character gets no completions.
  ime.ProcessChar('w');
  EXPECT_TRUE(ime.BuildCandidates().size() <= 3U);
  ime.ProcessCancel();

  // Exact dictionary word with no longer entries keeps the previous
  // three-candidate list unchanged.
  for (const char c : std::string("wifi")) {
    ime.ProcessChar(c);
  }
  const auto wifiCands = ime.BuildCandidates();
  EXPECT_EQ(wifiCands.size(), 3U);
  EXPECT_EQ(wifiCands[0], "ওয়াইফাই");
  EXPECT_EQ(wifiCands[1], "ওইফি");
  EXPECT_EQ(wifiCands[2], "wifi");
  ime.ProcessCancel();

  // Auto-correct disabled: the auto-correct dictionary offers nothing.
  auto settings = ime.GetSettings();
  settings.phoneticAutoCorrect = false;
  ime.SetSettings(settings);
  for (const char c : std::string("wi")) {
    ime.ProcessChar(c);
  }
  EXPECT_TRUE(ime.BuildCandidates().size() <= 3U);
  ime.ProcessCancel();

  // Fixed layouts never consult the phonetic dictionary for candidates.
  settings = ime.GetSettings();
  settings.phoneticAutoCorrect = true;
  settings.currentLayout = LayoutId::National;
  ime.SetSettings(settings);
  for (const char c : std::string("wi")) {
    ime.ProcessChar(c);
  }
  EXPECT_EQ(ime.BuildCandidates().size(), 1U);
  ime.ProcessCancel();
}

SUBORNO_TEST(AutoCorrectDictionary, FindKeysWithPrefixRankingAndIndexSync) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromJsonString(R"json({"wifi":"waifai","wiki":"uiki",)json"
                                            R"json("wikipedia":"uikipeDia","win":"uin",)json"
                                            R"json("other":"x"})json"));
  // Exact key excluded, shortest first, lexicographic tie-break.
  const auto keys = dictionary.FindKeysWithPrefix("wi", 16);
  EXPECT_EQ(keys.size(), 4U);
  EXPECT_EQ(keys[0], "win");
  EXPECT_EQ(keys[1], "wifi");
  EXPECT_EQ(keys[2], "wiki");
  EXPECT_EQ(keys[3], "wikipedia");
  EXPECT_EQ(dictionary.FindKeysWithPrefix("wi", 2).size(), 2U);
  EXPECT_TRUE(dictionary.FindKeysWithPrefix("", 16).empty());
  EXPECT_TRUE(dictionary.FindKeysWithPrefix("zz", 16).empty());

  // The sorted index stays in sync across insert, overwrite, reload,
  // and clear.
  dictionary.SetEntry("wireless", "warles");
  EXPECT_EQ(dictionary.FindKeysWithPrefix("wire", 16).size(), 1U);
  dictionary.SetEntry("wifi", "wai-fai");
  EXPECT_EQ(dictionary.FindKeysWithPrefix("wi", 16).size(), 5U);
  EXPECT_TRUE(dictionary.LoadFromJsonString(R"json({"abx":"1"})json"));
  EXPECT_TRUE(dictionary.FindKeysWithPrefix("wi", 16).empty());
  EXPECT_EQ(dictionary.FindKeysWithPrefix("ab", 16).size(), 1U);
  dictionary.Clear();
  EXPECT_TRUE(dictionary.FindKeysWithPrefix("ab", 16).empty());
}

SUBORNO_TEST(ImeEngine, CandidateGenerationPerformance) {
  ImeEngine ime;
  EXPECT_TRUE(
      ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  for (const char c : std::string("ba")) {
    ime.ProcessChar(c);
  }
  constexpr int kIterations = 2000;
  std::size_t totalCandidates = 0;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < kIterations; ++i) {
    totalCandidates += ime.BuildCandidates().size();
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double avgUs =
      static_cast<double>(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count()) /
      kIterations;
  std::cout << "[PERF] CandidateGeneration(ba, " << (totalCandidates / kIterations)
            << " candidates)=" << avgUs << "us (" << kIterations << " runs)\n";
  EXPECT_TRUE(avgUs < kPerfBudgetUs); // 0.5 ms/keystroke; relaxed under sanitizers
}

SUBORNO_TEST(ImeEngine, SuggestionCandidatesBelowRuleConversion) {
  ImeEngine ime;
  const std::string lexicon = "ami\tআমি\t1000\nbangla\tবাংলা\t900\nbangladesh\tবাংলাদেশ\t800\n"
                              "bhalo\tভালো\t700\nvalo\tভালো\t650\n";
  const std::string nextWord = "আমি\tবাংলা\t50\nআমি\tভালো\t30\n";
  EXPECT_TRUE(ime.LoadSuggestionData(lexicon, nextWord));
  EXPECT_TRUE(ime.HasSuggestionData());
  EXPECT_TRUE(ime.Wfst()->IsTrained());

  // The rule conversion keeps rank 1 (no silent autocorrect); the
  // suggestion layer only fills the slots below it.
  for (const char c : std::string("ami")) {
    ime.ProcessChar(c);
  }
  const std::vector<std::string> candidates = ime.BuildCandidates();
  EXPECT_TRUE(!candidates.empty());
  EXPECT_EQ(candidates.front(), ime.ConvertString("ami", true));
  EXPECT_TRUE(candidates.size() <= ImeEngine::kMaxCandidates);
  EXPECT_EQ(candidates.back(), "ami"); // raw escape hatch survives
  ime.ProcessCancel();

  // Next-word comes from the loaded table.
  const std::vector<std::string> predicted = ime.PredictNextWords("আমি");
  EXPECT_TRUE(!predicted.empty());
  EXPECT_EQ(predicted.front(), "বাংলা");

  // The setting turns the layer off without unloading data.
  SettingsState settings = ime.GetSettings();
  settings.suggestionCandidates = false;
  ime.SetSettings(settings);
  for (const char c : std::string("banglades")) {
    ime.ProcessChar(c);
  }
  const std::vector<std::string> withoutSuggestions = ime.BuildCandidates();
  EXPECT_TRUE(std::ranges::find(withoutSuggestions, "বাংলাদেশ") == withoutSuggestions.end());
  ime.ProcessCancel();

  // Malformed data is rejected and previous data stays.
  EXPECT_FALSE(ime.LoadSuggestionData("bad line without tabs\n", ""));
  EXPECT_TRUE(ime.HasSuggestionData());
}

SUBORNO_TEST(ImeEngine, SuggestionPackLoadTrainsWfstInBackground) {
  // Build a SUBDAT1 pack the same way the offline packer does.
  SuggestionEngine packer;
  const std::string lexicon = "ami\tআমি\t1000\nbangla\tবাংলা\t900\nbangladesh\tবাংলাদেশ\t800\n";
  EXPECT_TRUE(packer.LoadLexiconTsv(lexicon));
  const auto pack = std::make_shared<const std::string>(packer.SerializeLexiconPack());
  EXPECT_TRUE(!pack->empty());

  ImeEngine ime;
  const std::span<const std::byte> bytes(reinterpret_cast<const std::byte *>(pack->data()),
                                         pack->size());
  EXPECT_TRUE(ime.LoadSuggestionPack(bytes, pack, "আমি\tবাংলা\t50\n"));
  // Lexicon suggestions are available immediately, before WFST training
  // finishes: activation must not wait for training.
  EXPECT_TRUE(ime.HasSuggestionData());
  for (const char c : std::string("ami")) {
    ime.ProcessChar(c);
  }
  const std::vector<std::string> candidates = ime.BuildCandidates();
  EXPECT_TRUE(!candidates.empty());
  EXPECT_EQ(candidates.front(), ime.ConvertString("ami", true));
  ime.ProcessCancel();

  // Background training publishes eventually.
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!ime.WfstReady() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_TRUE(ime.WfstReady());
  EXPECT_TRUE(ime.Wfst()->IsTrained());
}

namespace {

// A pack large enough that background WFST training is still running
// when the caller immediately reloads or destroys the engine.
std::shared_ptr<const std::string> LargeLexiconPack(std::size_t entries) {
  std::string lexicon;
  for (std::size_t i = 0; i < entries; ++i) {
    std::string roman = "shobdo";
    for (std::size_t n = i; n > 0; n /= 26) {
      roman.push_back(static_cast<char>('a' + (n % 26)));
    }
    lexicon += roman + "\tবাংলা\t10\n";
  }
  SuggestionEngine packer;
  EXPECT_TRUE(packer.LoadLexiconTsv(lexicon));
  return std::make_shared<const std::string>(packer.SerializeLexiconPack());
}

std::span<const std::byte> PackBytes(const std::shared_ptr<const std::string> &pack) {
  return {reinterpret_cast<const std::byte *>(pack->data()), pack->size()};
}

} // namespace

SUBORNO_TEST(ImeEngine, WfstSnapshotSurvivesReloadUnchanged) {
  ImeEngine ime;
  EXPECT_TRUE(!ime.WfstReady());
  EXPECT_TRUE(!ime.Wfst()->IsTrained()); // never null, untrained before publish
  EXPECT_TRUE(ime.LoadSuggestionData("ami\tআমি\t1000\nbangla\tবাংলা\t900\n", ""));
  const auto snapshot = ime.Wfst();
  EXPECT_TRUE(snapshot->IsTrained());
  EXPECT_EQ(snapshot->TrainingPairCount(), 2U);

  EXPECT_TRUE(ime.LoadSuggestionData("ami\tআমি\t1000\n", ""));
  // The held snapshot is the old immutable model; the engine now
  // publishes a different one. Neither read races the other.
  EXPECT_EQ(snapshot->TrainingPairCount(), 2U);
  EXPECT_TRUE(ime.Wfst() != snapshot);
  EXPECT_EQ(ime.Wfst()->TrainingPairCount(), 1U);
}

SUBORNO_TEST(ImeEngine, StaleBackgroundWfstPublishCannotOverwriteReload) {
  const auto pack = LargeLexiconPack(30000);
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadSuggestionPack(PackBytes(pack), pack, ""));
  // Reload synchronously while background training is in flight. This
  // must neither join/stall on that training nor let its late publish
  // overwrite the newer model.
  const auto reloadStart = std::chrono::steady_clock::now();
  EXPECT_TRUE(ime.LoadSuggestionData("ami\tআমি\t1000\n", ""));
  const auto reloadMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - reloadStart)
                            .count();
  EXPECT_TRUE(reloadMs < 5000);
  const auto published = ime.Wfst();
  EXPECT_EQ(published->TrainingPairCount(), 1U);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (std::chrono::steady_clock::now() < deadline) {
    EXPECT_TRUE(ime.Wfst() == published);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
}

SUBORNO_TEST(ImeEngine, DestroyingEngineDuringWfstTrainingIsSafe) {
  const auto pack = LargeLexiconPack(30000);
  {
    ImeEngine ime;
    EXPECT_TRUE(ime.LoadSuggestionPack(PackBytes(pack), pack, ""));
    // Scope exit destroys the engine with training in flight: no join
    // stall, and the detached thread's late publish lands in the
    // orphaned slot instead of freed engine memory.
  }
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadSuggestionData("ami\tআমি\t1000\n", ""));
  EXPECT_TRUE(ime.WfstReady());
  EXPECT_TRUE(ime.Wfst()->IsTrained());
}
