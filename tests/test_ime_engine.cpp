// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/ImeEngine.h"

#include <chrono>
#include <iostream>

using namespace suborno::engine;

SUBORNO_TEST(ImeEngine, CompositionLifecycleAndBackspace) {
  ImeEngine ime;
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/bn-khipro.mim")));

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
  EXPECT_EQ(cands[0], "ওয়াইফাই");  // Auto-correct primary
  EXPECT_EQ(cands[1], "ওইফি");      // Direct phonetic
  EXPECT_EQ(cands[2], "wifi");       // Raw ASCII

  auto sel = ime.SelectCandidate(1);
  EXPECT_EQ(sel.committedUtf8, "ওইফি");
  EXPECT_FALSE(ime.IsComposing());
}

SUBORNO_TEST(ImeEngine, PerformanceMeasurement) {
  ImeEngine ime;
  const auto tDict0 = std::chrono::steady_clock::now();
  EXPECT_TRUE(ime.LoadAutoCorrectDictionary(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(ime.LoadKhiproSpec(suborno::test::AssetPath("layouts/bn-khipro.mim")));
  const auto tDict1 = std::chrono::steady_clock::now();
  const auto loadUs = std::chrono::duration_cast<std::chrono::microseconds>(tDict1 - tDict0).count();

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
  EXPECT_TRUE(avgUs < 500.0);  // Well under 0.5 ms per keystroke conversion
}
