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

SUBORNO_TEST(ImeEngine, CandidateGenerationAndSelection) {
  ImeEngine ime;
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
  ime.Dictionary().SetEntry("zqvrule", "পরীক্ষা-সংশোধিত");
  ime.SetLearntChoices({{"zqvrule", "পরীক্ষা"}, {"otherkey", "অন্য"}});
  const auto removed = ime.PruneLearntChoicesConflictingWithDictionary();
  EXPECT_EQ(removed.size(), 1U);
  EXPECT_EQ(removed[0], "zqvrule");
  for (const char c : std::string("zqvrule")) {
    ime.ProcessChar(c);
  }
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
  EXPECT_EQ(st.enabledLayouts.size(), 1U);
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
  EXPECT_EQ(cands.size(), ImeEngine::kMaxCandidates);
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
  EXPECT_EQ(cands.size(), ImeEngine::kMaxCandidates);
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
  EXPECT_TRUE(ime.Wfst().IsTrained());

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
  EXPECT_TRUE(ime.Wfst().IsTrained());
}
