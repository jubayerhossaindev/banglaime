// SPDX-License-Identifier: GPL-3.0-or-later
#include "ImeEngine.h"
#include "test_framework.h"

#include <chrono>
#include <iostream>
#include <type_traits>

using namespace suborno::engine;

SUBORNO_TEST(ImeEngine, CompositionLifecycleAndBackspace) {
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/phonetic/bn-khipro.mim")));

  auto u1 = ime.ProcessChar('a');
  EXPECT_TRUE(u1.composing);
  EXPECT_EQ(u1.composedUtf8, "আ");

  auto u2 = ime.ProcessChar('m');
  auto u3 = ime.ProcessChar('i');
  EXPECT_EQ(u3.composedUtf8, "আমি");

  auto ub = ime.ProcessBackspace();
  EXPECT_TRUE(ub.composing);
  EXPECT_EQ(ub.composedUtf8, "আম");

  auto uc = ime.ProcessCommit();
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
  auto sw = ime.SwitchToLayout(LayoutId::AvroPhonetic);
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
  auto togOff = ime.ToggleImeEnabled();
  EXPECT_EQ(togOff.committedUtf8, "বাংলা");
  EXPECT_FALSE(ime.GetSettings().imeEnabled);

  auto passthrough = ime.ProcessChar('h');
  EXPECT_FALSE(passthrough.handled);

  // Toggle back on
  ime.ToggleImeEnabled();
  EXPECT_TRUE(ime.GetSettings().imeEnabled);
}

SUBORNO_TEST(ImeEngine, CandidateGenerationAndSelection) {
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));

  for (char c : std::string("wifi")) {
    ime.ProcessChar(c);
  }
  const auto cands = ime.BuildCandidates();
  EXPECT_TRUE(cands.size() >= 3);
  EXPECT_EQ(cands[0], "ওয়াইফাই"); // Auto-correct primary
  EXPECT_EQ(cands[1], "ওইফি");    // Direct phonetic
  EXPECT_EQ(cands[2], "wifi");    // Raw ASCII

  auto sel = ime.SelectCandidate(1);
  EXPECT_EQ(sel.committedUtf8, "ওইফি");
  EXPECT_FALSE(ime.IsComposing());
}

SUBORNO_TEST(ImeEngine, PerformanceMeasurement) {
  ImeEngine ime;
  const auto tDict0 = std::chrono::steady_clock::now();
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));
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

  std::cout << "[PERF] AssetLoad(ac.json+bn-khipro.mim)=" << loadUs
            << "us, AvgWordTransliteration=" << avgUs << "us (" << kIterations << " runs)\n";
  EXPECT_TRUE(avgUs < 500.0); // Well under 0.5 ms per keystroke conversion
}

SUBORNO_TEST(ImeEngine, CandidateChoiceLearningAndNextWordPrediction) {
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));

  // Type 'wifi' and pick secondary direct transliteration ('ওইফি')
  for (char c : std::string("wifi"))
    ime.ProcessChar(c);
  auto sel = ime.SelectCandidate(1);
  EXPECT_EQ(sel.committedUtf8, "ওইফি");

  // Re-typing 'wifi' should now promote the learnt candidate 'ওইফি' first
  for (char c : std::string("wifi"))
    ime.ProcessChar(c);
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
  ime.Dictionary().SetEntry("zqvrule", "পরীক্ষা-সংশোধিত");
  ime.SetLearntChoices({{"zqvrule", "পরীক্ষা"}, {"otherkey", "অন্য"}});
  const auto removed = ime.PruneLearntChoicesConflictingWithDictionary();
  EXPECT_EQ(removed.size(), 1u);
  EXPECT_EQ(removed[0], "zqvrule");
  for (char c : std::string("zqvrule"))
    ime.ProcessChar(c);
  const auto cands = ime.BuildCandidates();
  EXPECT_TRUE(!cands.empty());
  EXPECT_EQ(cands[0], "পরীক্ষা-সংশোধিত");
  ime.ProcessCancel();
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
  EXPECT_EQ(st.enabledLayouts.size(), 1u);
  EXPECT_EQ(st.enabledLayouts[0], LayoutId::National);
  EXPECT_EQ(st.currentLayout, LayoutId::National);
  EXPECT_EQ(st.typingStyle, TypingStyle::Normal);
  EXPECT_EQ(st.theme, ThemeId::Default);

  EXPECT_EQ(std::string(ThemeDisplayName(ThemeId::Air)), "Suborno Air");
  EXPECT_EQ(std::string(ThemeDisplayName(ThemeId::Silk)), "Suborno Silk");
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
  EXPECT_EQ(snapshot.size(), 4u);
  EXPECT_EQ(snapshot.at("quote"), "a\"b");
}
