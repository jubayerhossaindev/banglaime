// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "SuggestionEngine.h"
#include "WfstModel.h"
#include "test_framework.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace suborno::engine;

namespace {

void MakeEngine(SuggestionEngine &engine) {
  const bool loaded = engine.LoadLexiconTsv("# roman\tbangla\tfrequency\n"
                                            "ami\tআমি\t900\n"
                                            "amar\tআমার\t850\n"
                                            "amader\tআমাদের\t400\n"
                                            "bangla\tবাংলা\t950\n"
                                            "bangladesh\tবাংলাদেশ\t700\n"
                                            "bhalo\tভালো\t600\n"
                                            "valo\tভালো\t50\n"
                                            "school\tস্কুল\t500\n"
                                            "iskul\tস্কুল\t80\n"
                                            "computer\tকম্পিউটার\t450\n"
                                            "dhaka\tঢাকা\t650\n"
                                            "shundor\tসুন্দর\t300\n"
                                            "sundor\tসুন্দর\t120\n");
  EXPECT_TRUE(loaded);
}

bool Contains(const std::vector<Suggestion> &suggestions, const std::string &text) {
  return std::ranges::any_of(suggestions,
                             [&text](const Suggestion &item) { return item.text == text; });
}

// Crafted-pack helpers: patch a little-endian u32, then re-seal the
// FNV-1a trailer so only the structural validation can reject it.
std::uint32_t PackU32(const std::string &pack, std::size_t offset) {
  std::uint32_t value = 0;
  for (unsigned int i = 0; i < 4U; ++i) {
    value |= static_cast<std::uint32_t>(static_cast<unsigned char>(pack[offset + i])) << (8U * i);
  }
  return value;
}

void PatchPackU32(std::string &pack, std::size_t offset, std::uint32_t value) {
  for (unsigned int i = 0; i < 4U; ++i) {
    pack[offset + i] = static_cast<char>((value >> (8U * i)) & 0xffU);
  }
}

void ResealPack(std::string &pack) {
  std::uint64_t hash = 1469598103934665603ULL;
  for (std::size_t i = 0; i + 8 < pack.size(); ++i) {
    hash ^= static_cast<unsigned char>(pack[i]);
    hash *= 1099511628211ULL;
  }
  for (unsigned int i = 0; i < 8U; ++i) {
    pack[pack.size() - 8 + i] = static_cast<char>((hash >> (8U * i)) & 0xffU);
  }
}

} // namespace

SUBORNO_TEST(SuggestionEngine, LexiconLoadAndPrefixCompletion) {
  SuggestionEngine engine;
  MakeEngine(engine);
  EXPECT_EQ(engine.LexiconSize(), std::size_t{13});

  const std::vector<Suggestion> completions = engine.Complete("ama", 6);
  EXPECT_TRUE(completions.size() >= 2);
  EXPECT_EQ(completions.front().text, "আমার");

  // An exact key outranks its own longer completions.
  const std::vector<Suggestion> exact = engine.Complete("bangla", 6);
  EXPECT_EQ(exact.front().text, "বাংলা");
  EXPECT_TRUE(Contains(exact, "বাংলাদেশ"));

  EXPECT_TRUE(engine.Complete("zzz", 6).empty());
  EXPECT_TRUE(engine.Complete("", 6).empty());
  EXPECT_TRUE(engine.Complete("ami", 0).empty());
}

SUBORNO_TEST(SuggestionEngine, MalformedLexiconKeepsPreviousData) {
  SuggestionEngine engine;
  MakeEngine(engine);
  EXPECT_FALSE(engine.LoadLexiconTsv("ami\tআমি\nbroken-line-without-tab\n"));
  EXPECT_EQ(engine.LexiconSize(), std::size_t{13});
  EXPECT_FALSE(engine.LoadLexiconTsv("ami\tআমি\tnot-a-count\n"));
  EXPECT_FALSE(engine.LoadLexiconTsv("ami1\tআমি\t10\n"));
  EXPECT_EQ(engine.LexiconSize(), std::size_t{13});
}

SUBORNO_TEST(SuggestionEngine, SmartCorrectionRanksExactAndEquivalences) {
  SuggestionEngine engine;
  MakeEngine(engine);

  const std::vector<Suggestion> exact = engine.Correct("bangla", 6);
  EXPECT_EQ(exact.front().text, "বাংলা");

  // One deletion away from "bangla".
  const std::vector<Suggestion> deleted = engine.Correct("bangl", 6);
  EXPECT_TRUE(Contains(deleted, "বাংলা"));

  // Transposed letters.
  const std::vector<Suggestion> swapped = engine.Correct("amra", 6);
  EXPECT_TRUE(Contains(swapped, "আমার"));

  // Spelling equivalence: "valo" is in the lexicon, and the corrected
  // form still surfaces ভালো first for the common "bhalo" spelling.
  const std::vector<Suggestion> equivalence = engine.Correct("falo", 6);
  EXPECT_TRUE(Contains(equivalence, "ভালো"));

  EXPECT_TRUE(engine.Correct("qqqqqq", 6).empty());
}

SUBORNO_TEST(SuggestionEngine, NextWordBigramAndTrigramBackoff) {
  SuggestionEngine engine;
  MakeEngine(engine);
  EXPECT_TRUE(engine.LoadNextWordTsv("আমি\tবাংলা\t80\n"
                                     "আমি\tভালো\t40\n"
                                     "আমার\tসোনার\t90\n"
                                     "আমার\tসোনার\tবাংলা\t70\n"
                                     "আমার\tসোনার\tদেশ\t20\n"));
  EXPECT_EQ(engine.BigramContextCount(), std::size_t{2});
  EXPECT_EQ(engine.TrigramContextCount(), std::size_t{1});

  const std::vector<Suggestion> bigram = engine.PredictNext("আমি", 6);
  EXPECT_EQ(bigram.size(), std::size_t{2});
  EXPECT_EQ(bigram.front().text, "বাংলা");

  const std::vector<Suggestion> trigram = engine.PredictNext("আমার", "সোনার", 6);
  EXPECT_EQ(trigram.front().text, "বাংলা");
  EXPECT_TRUE(Contains(trigram, "দেশ"));

  // Unknown trigram context backs off to the bigram table.
  const std::vector<Suggestion> backoff = engine.PredictNext("অজানা", "আমি", 6);
  EXPECT_EQ(backoff.front().text, "বাংলা");

  EXPECT_TRUE(engine.PredictNext("অজানা", 6).empty());
  EXPECT_FALSE(engine.LoadNextWordTsv("আমি\tবাংলা\tzero\n"));
  EXPECT_EQ(engine.BigramContextCount(), std::size_t{2});
}

SUBORNO_TEST(SuggestionEngine, TransducerDecodeIsFrequencyRanked) {
  SuggestionEngine engine;
  MakeEngine(engine);
  const WeightedTransducer transducer = engine.BuildTransducer();
  EXPECT_TRUE(transducer.ArcCount() > 0);

  const std::vector<Suggestion> decoded = transducer.Decode("bangla", 6);
  EXPECT_EQ(decoded.size(), std::size_t{1});
  EXPECT_EQ(decoded.front().text, "বাংলা");

  // Two Roman keys can share one Bangla word; each decodes on its own.
  const std::vector<Suggestion> bhalo = transducer.Decode("bhalo", 6);
  EXPECT_EQ(bhalo.front().text, "ভালো");
  const std::vector<Suggestion> valo = transducer.Decode("valo", 6);
  EXPECT_EQ(valo.front().text, "ভালো");
  EXPECT_TRUE(transducer.Decode("unknown", 6).empty());
  EXPECT_TRUE(transducer.Decode("bangl", 6).empty());
}

SUBORNO_TEST(WeightedTransducer, EpsilonArcsAndNBestOrder) {
  WeightedTransducer transducer(0);
  EXPECT_TRUE(transducer.AddArc(WeightedTransducer::Arc{
      .from = 0,
      .to = 1,
      .input = 'a',
      .output = "আ",
      .weight = 0.5,
      .inputText = {},
  }));
  EXPECT_TRUE(transducer.AddArc(WeightedTransducer::Arc{
      .from = 0,
      .to = 2,
      .input = '\0',
      .output = "",
      .weight = 0.1,
      .inputText = {},
  }));
  EXPECT_TRUE(transducer.AddArc(WeightedTransducer::Arc{
      .from = 2,
      .to = 3,
      .input = 'a',
      .output = "অ",
      .weight = 0.1,
      .inputText = {},
  }));
  EXPECT_TRUE(transducer.SetFinal(1, 0.0));
  EXPECT_TRUE(transducer.SetFinal(3, 0.0));
  EXPECT_FALSE(transducer.AddArc(WeightedTransducer::Arc{
      .from = 0,
      .to = 1,
      .input = 'a',
      .output = "x",
      .weight = -1.0,
      .inputText = {},
  }));

  const std::vector<Suggestion> decoded = transducer.Decode("a", 6);
  EXPECT_EQ(decoded.size(), std::size_t{2});
  EXPECT_EQ(decoded.front().text, "অ");
  EXPECT_EQ(decoded.back().text, "আ");
}

SUBORNO_TEST(SuggestionEngine, AddEntryMergesDuplicates) {
  SuggestionEngine engine;
  MakeEngine(engine);
  EXPECT_TRUE(
      engine.AddLexiconEntry(LexiconEntry{.roman = "ami", .bangla = "আমি", .frequency = 100}));
  EXPECT_EQ(engine.LexiconSize(), std::size_t{13});
  EXPECT_TRUE(
      engine.AddLexiconEntry(LexiconEntry{.roman = "tumi", .bangla = "তুমি", .frequency = 800}));
  EXPECT_EQ(engine.LexiconSize(), std::size_t{14});
  const std::vector<Suggestion> tumi = engine.Complete("tum", 6);
  EXPECT_EQ(tumi.front().text, "তুমি");
  EXPECT_FALSE(
      engine.AddLexiconEntry(LexiconEntry{.roman = "bad key", .bangla = "খারাপ", .frequency = 1}));
}

SUBORNO_TEST(JointSequenceModel, TrainAndDecodeSeenAndUnseenCombinations) {
  const std::vector<TransliterationPair> pairs = {
      {.roman = "bangla", .bangla = "বাংলা", .count = 100},
      {.roman = "bangladesh", .bangla = "বাংলাদেশ", .count = 80},
      {.roman = "desh", .bangla = "দেশ", .count = 60},
      {.roman = "amar", .bangla = "আমার", .count = 90},
      {.roman = "tomar", .bangla = "তোমার", .count = 70},
      {.roman = "shundor", .bangla = "সুন্দর", .count = 50},
      {.roman = "shohor", .bangla = "শহর", .count = 40},
      {.roman = "kemon", .bangla = "কেমন", .count = 55},
      {.roman = "acho", .bangla = "আছো", .count = 45},
  };
  JointSequenceModel model;
  EXPECT_FALSE(model.IsTrained());
  EXPECT_TRUE(model.Decode("bangla", 6).empty());
  EXPECT_TRUE(model.Train(pairs));
  EXPECT_TRUE(model.IsTrained());
  EXPECT_TRUE(model.JointTokenCount() > 0);
  EXPECT_EQ(model.TrainingPairCount(), pairs.size());

  const std::vector<Suggestion> seen = model.Decode("bangla", 6);
  EXPECT_TRUE(!seen.empty());
  EXPECT_EQ(seen.front().text, "বাংলা");

  const std::vector<Suggestion> seenLong = model.Decode("bangladesh", 6);
  EXPECT_EQ(seenLong.front().text, "বাংলাদেশ");

  // Unseen combination of seen chunks: amar + desh.
  const std::vector<Suggestion> unseen = model.Decode("amardesh", 6);
  EXPECT_TRUE(Contains(unseen, "আমারদেশ"));

  EXPECT_TRUE(model.Decode("", 6).empty());
  EXPECT_TRUE(model.Decode("bangla1", 6).empty());
}

SUBORNO_TEST(JointSequenceModel, InvalidTrainingKeepsPreviousModel) {
  JointSequenceModel model;
  const std::vector<TransliterationPair> good = {{.roman = "ami", .bangla = "আমি", .count = 10}};
  EXPECT_TRUE(model.Train(good));
  const std::vector<TransliterationPair> bad = {{.roman = "ami1", .bangla = "আমি", .count = 10}};
  EXPECT_FALSE(model.Train(bad));
  EXPECT_EQ(model.TrainingPairCount(), std::size_t{1});
  const std::vector<Suggestion> decoded = model.Decode("ami", 6);
  EXPECT_EQ(decoded.front().text, "আমি");
}

SUBORNO_TEST(SuggestionEngine, LexiconPackRoundTripAndCorruption) {
  SuggestionEngine engine;
  MakeEngine(engine);
  const std::string pack = engine.SerializeLexiconPack();
  EXPECT_TRUE(!pack.empty());

  SuggestionEngine restored;
  EXPECT_TRUE(restored.LoadLexiconPack(pack));
  EXPECT_EQ(restored.LexiconSize(), engine.LexiconSize());
  const std::vector<Suggestion> ami = restored.Correct("ami", 6);
  EXPECT_EQ(ami.front().text, "আমি");

  // Corruption and truncation are rejected atomically.
  std::string corrupt = pack;
  const std::size_t corruptIndex = corrupt.size() / 2;
  corrupt[corruptIndex] = static_cast<char>(
      static_cast<unsigned int>(static_cast<unsigned char>(corrupt[corruptIndex])) ^ 0x5aU);
  EXPECT_FALSE(restored.LoadLexiconPack(corrupt));
  EXPECT_EQ(restored.LexiconSize(), engine.LexiconSize());
  EXPECT_FALSE(restored.LoadLexiconPack(pack.substr(0, pack.size() - 3)));
  EXPECT_FALSE(restored.LoadLexiconPack("not a pack"));
  EXPECT_EQ(restored.LexiconSize(), engine.LexiconSize());
}

SUBORNO_TEST(SuggestionEngine, MappedPackQueriesMatchInMemory) {
  SuggestionEngine engine;
  MakeEngine(engine);
  const std::string pack = engine.SerializeLexiconPack();
  SuggestionEngine mapped;
  EXPECT_TRUE(mapped.LoadLexiconPack(pack));
  EXPECT_TRUE(mapped.HasMappedLexicon());
  EXPECT_EQ(mapped.LexiconSize(), engine.LexiconSize());
  const std::vector<Suggestion> complete = mapped.Complete("ban", 6);
  EXPECT_TRUE(Contains(complete, "বাংলা"));
  const std::vector<Suggestion> correct = mapped.Correct("ami", 6);
  EXPECT_EQ(correct.front().text, "আমি");
  EXPECT_EQ(mapped.Entries().size(), engine.LexiconSize());
  // Serialising a mapped lexicon returns the pack unchanged.
  EXPECT_EQ(mapped.SerializeLexiconPack(), pack);
}

SUBORNO_TEST(SuggestionEngine, CraftedPackTerminalAndEntryRangesRejected) {
  SuggestionEngine engine;
  MakeEngine(engine);
  const std::string pack = engine.SerializeLexiconPack();
  SuggestionEngine restored;
  EXPECT_TRUE(restored.LoadLexiconPack(pack));

  const std::uint32_t entryCount = PackU32(pack, 12);
  const std::uint32_t nodeCount = PackU32(pack, 16);
  const std::uint32_t poolCount = PackU32(pack, 20);
  const std::uint32_t terminalCount = PackU32(pack, 24);
  const std::size_t terminalsOffset = PackU32(pack, 32);
  const std::size_t entriesOffset = PackU32(pack, 36);
  EXPECT_TRUE(terminalCount > 1);

  // Last terminal's entry range running past the entries section was
  // an out-of-bounds read in MappedTerminalSuggestions/Entries.
  std::string crafted = pack;
  PatchPackU32(crafted, terminalsOffset + ((terminalCount - 1) * 8ULL) + 4, entryCount + 1000);
  ResealPack(crafted);
  EXPECT_FALSE(restored.LoadLexiconPack(crafted));

  // Terminal naming a node outside the double array.
  crafted = pack;
  PatchPackU32(crafted, terminalsOffset + ((terminalCount - 1) * 8ULL), nodeCount + 5);
  ResealPack(crafted);
  EXPECT_FALSE(restored.LoadLexiconPack(crafted));

  // Duplicate terminal node breaks the sorted-by-node contract the
  // binary search relies on.
  crafted = pack;
  PatchPackU32(crafted, terminalsOffset + 8, PackU32(pack, terminalsOffset));
  ResealPack(crafted);
  EXPECT_FALSE(restored.LoadLexiconPack(crafted));

  // Entry naming a pool string that does not exist.
  crafted = pack;
  const std::uint32_t packed = PackU32(pack, entriesOffset);
  PatchPackU32(crafted, entriesOffset, (packed & 0xff000000U) | poolCount);
  ResealPack(crafted);
  EXPECT_FALSE(restored.LoadLexiconPack(crafted));

  // The last valid lexicon survives every rejected pack.
  EXPECT_EQ(restored.LexiconSize(), engine.LexiconSize());
  EXPECT_EQ(restored.Correct("ami", 6).front().text, "আমি");
  EXPECT_EQ(restored.Entries().size(), engine.LexiconSize());
}

SUBORNO_TEST(SuggestionEngine, CraftedPackCycleAndHugeMaxScoreRejected) {
  SuggestionEngine engine;
  MakeEngine(engine);
  const std::string pack = engine.SerializeLexiconPack();
  SuggestionEngine restored;
  EXPECT_TRUE(restored.LoadLexiconPack(pack));

  const std::size_t nodesOffset = PackU32(pack, 28);
  const std::size_t terminalsOffset = PackU32(pack, 32);
  const std::uint32_t terminalNode = PackU32(pack, terminalsOffset);

  // Self-parented terminal node: base makes code 1 land on itself and
  // check names itself, a parent cycle Entries() must never walk.
  std::string crafted = pack;
  PatchPackU32(crafted, nodesOffset + (terminalNode * 8ULL), terminalNode - 1);
  PatchPackU32(crafted, nodesOffset + (terminalNode * 8ULL) + 4, terminalNode);
  ResealPack(crafted);
  EXPECT_FALSE(restored.LoadLexiconPack(crafted));

  // maxScore far beyond log1p(uint32 max) made Entries() cast an
  // out-of-range expm1 to uint32 (undefined behaviour).
  crafted = pack;
  const float huge = 1.0e30F;
  std::uint32_t hugeBits = 0;
  std::memcpy(&hugeBits, &huge, 4);
  PatchPackU32(crafted, 48, hugeBits);
  ResealPack(crafted);
  EXPECT_FALSE(restored.LoadLexiconPack(crafted));

  EXPECT_EQ(restored.Entries().size(), engine.LexiconSize());
}

SUBORNO_TEST(SuggestionEngine, TabAmplificationRejectedAndTopKClamped) {
  SuggestionEngine engine;
  MakeEngine(engine);

  // A line of nothing but tabs is a fifth field, refused without
  // allocating a field per tab; the loaded lexicon survives.
  const std::string tabFlood = "ami\tআমি" + std::string(100000, '\t') + "\n";
  EXPECT_FALSE(engine.LoadLexiconTsv(tabFlood));
  EXPECT_FALSE(engine.LoadNextWordTsv("আমি\tবাংলা\t5" + std::string(100000, '\t') + "\n"));
  EXPECT_EQ(engine.LexiconSize(), std::size_t{13});
  EXPECT_EQ(engine.Complete("ami", 6).front().text, "আমি");

  // Unbounded limits clamp to the top-K bound instead of wrapping
  // pool arithmetic (maxResults * 8 / + 2) or collecting everything.
  constexpr std::size_t kUnbounded = std::numeric_limits<std::size_t>::max();
  EXPECT_FALSE(engine.Complete("ama", kUnbounded).empty());
  EXPECT_FALSE(engine.Correct("bangla", kUnbounded).empty());
  EXPECT_TRUE(engine.LoadNextWordTsv("আমি\tবাংলা\t80\nআমি\tভালো\t20\n"));
  EXPECT_EQ(engine.PredictNext("আমি", kUnbounded).size(), std::size_t{2});
  EXPECT_EQ(engine.PredictNext("আমি", "বাংলা", kUnbounded).size(), std::size_t{0});
  const WeightedTransducer transducer = engine.BuildTransducer();
  EXPECT_FALSE(transducer.Decode("bangla", kUnbounded, kUnbounded).empty());
  EXPECT_FALSE(transducer.DecodeBeam("bangla", kUnbounded, kUnbounded).empty());

  // More completions than the bound: exactly the bound comes back.
  std::string lexicon;
  std::string nextWord;
  for (int i = 0; i < 1100; ++i) {
    std::string key = "a";
    key.push_back(static_cast<char>('a' + ((i / 676) % 26)));
    key.push_back(static_cast<char>('a' + ((i / 26) % 26)));
    key.push_back(static_cast<char>('a' + (i % 26)));
    lexicon += key + "\tক" + std::to_string(i) + "\t" + std::to_string(i + 1) + "\n";
    nextWord += "আমি\tক" + std::to_string(i) + "\t" + std::to_string(i + 1) + "\n";
  }
  SuggestionEngine wide;
  EXPECT_TRUE(wide.LoadLexiconTsv(lexicon));
  EXPECT_TRUE(wide.LoadNextWordTsv(nextWord));
  EXPECT_EQ(wide.Complete("a", kUnbounded).size(), std::size_t{1024});
  EXPECT_EQ(wide.PredictNext("আমি", kUnbounded).size(), std::size_t{1024});
  SuggestionEngine mapped;
  EXPECT_TRUE(mapped.LoadLexiconPack(wide.SerializeLexiconPack()));
  EXPECT_EQ(mapped.Complete("a", kUnbounded).size(), std::size_t{1024});
}
