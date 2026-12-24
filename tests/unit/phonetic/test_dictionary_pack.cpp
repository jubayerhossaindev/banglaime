// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Dictionary.h"
#include "test_framework.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <span>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#endif

// autocorrect.tsv is the source of truth, dictc compiles it to the sorted
// .sbd runtime form, and the SUBAC001 double-array pack remains a
// benchmark comparison. These tests pin the contract that every
// form answers identically, and that a malformed TSV, pack or .sbd
// never discards the last valid dictionary.

using suborno::engine::AutoCorrectDictionary;

namespace {

std::unordered_map<std::string, std::string> Fixture() {
  return {
      {"wifi", "waifai"}, {"xD", "xD"},         {"account", "aZkaunT"},
      {"ami", "ami"},     {"amader", "amader"}, {":)", ":)"},
  };
}

void ExpectFixtureAnswers(AutoCorrectDictionary &dictionary) {
  EXPECT_TRUE(dictionary.IsLoaded());
  EXPECT_EQ(dictionary.Size(), std::size_t{6});
  std::string value;
  EXPECT_TRUE(dictionary.Lookup("account", value));
  EXPECT_EQ(value, "aZkaunT");
  EXPECT_TRUE(dictionary.Lookup(":)", value));
  EXPECT_EQ(value, ":)");
  EXPECT_FALSE(dictionary.Lookup("missing", value));
  EXPECT_EQ(dictionary.SnapshotEntries(), Fixture());
  const std::vector<std::string> prefix = dictionary.FindKeysWithPrefix("ama", 10);
  EXPECT_EQ(prefix.size(), std::size_t{1});
  EXPECT_EQ(prefix.front(), "amader");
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

SUBORNO_TEST(DictionaryPack, TsvLoadAnswersLikeJson) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromTsvString(
      "wifi\twaifai\nxD\txD\naccount\taZkaunT\nami\tami\namader\tamader\n:)\t:)\n"));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, TsvGrammarMatchesDictc) {
  // The documented source grammar (comment lines, optional weight
  // and flags) must load through the runtime TSV loader exactly as
  // dictc accepts it; the two parsers may never disagree.
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromTsvString("# key\tvalue\tweight\tflags\n"
                                           "wifi\twaifai\t900\t0\n"
                                           "xD\txD\t500\tliteral\n"
                                           "account\taZkaunT\n"
                                           "ami\tami\r\n"
                                           "amader\tamader\t0\n"
                                           ":)\t:)\t1000\tliteral\n"));
  ExpectFixtureAnswers(dictionary);
  // Malformed weight/flags and an entry-less document are refused
  // whole, leaving the last valid dictionary untouched.
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\twaifai\t1001\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\twaifai\t-1\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\twaifai\t900\tliteral\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\twaifai\t900\tbogus\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\t\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("# only a comment\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString(""));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, TsvBomAndBoundsMatchDictc) {
  AutoCorrectDictionary dictionary;
  // A UTF-8 BOM from a Windows editor must not corrupt the first key.
  EXPECT_TRUE(dictionary.LoadFromTsvString(
      "\xEF\xBB\xBF"
      "wifi\twaifai\nxD\txD\naccount\taZkaunT\nami\tami\namader\tamader\n:)\t:)\n"));
  ExpectFixtureAnswers(dictionary);
  // dictc bounds the runtime loader used to accept past: a key over
  // 64 bytes, invalid UTF-8, a control byte, and a value too wide
  // for the .sbd u16 length all refuse the whole document.
  EXPECT_FALSE(dictionary.LoadFromTsvString(std::string(65, 'k') + "\tvalue\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\twaifai\xFF\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\twaifai\x01\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("wifi\t" + std::string(65536, 'v') + "\n"));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, PackRoundTripAnswersLikeTsv) {
  const std::string pack = AutoCorrectDictionary::BuildPack(Fixture());
  EXPECT_EQ(pack, AutoCorrectDictionary::BuildPack(Fixture())); // deterministic
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromPackBytes(pack));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, ShippedTsvIs386Rules) {
  AutoCorrectDictionary fromTsv;
  EXPECT_TRUE(fromTsv.LoadFromFile(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  EXPECT_EQ(fromTsv.Size(), std::size_t{386});
  AutoCorrectDictionary fromPack;
  EXPECT_TRUE(
      fromPack.LoadFromPackBytes(AutoCorrectDictionary::BuildPack(fromTsv.SnapshotEntries())));
  EXPECT_EQ(fromPack.SnapshotEntries(), fromTsv.SnapshotEntries());
  // The legacy JSON parser remains only for one-time per-user
  // migration in the Layout Editor; it is not a shipped form.
  AutoCorrectDictionary fromJson;
  EXPECT_TRUE(
      fromJson.LoadFromJsonString("{\"wifi\":\"waifai\",\"xD\":\"xD\",\"account\":\"aZkaunT\","
                                  "\"ami\":\"ami\",\"amader\":\"amader\",\":)\":\":)\"}"));
  ExpectFixtureAnswers(fromJson);
}

SUBORNO_TEST(DictionaryPack, MalformedTsvAndPackPreserveLastValid) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromPackBytes(AutoCorrectDictionary::BuildPack(Fixture())));
  EXPECT_FALSE(dictionary.LoadFromTsvString("no-tab-here\n"));
  EXPECT_FALSE(dictionary.LoadFromTsvString("a\tb\tc\n"));
  std::string corrupt = AutoCorrectDictionary::BuildPack(Fixture());
  corrupt[corrupt.size() / 2] =
      static_cast<char>(static_cast<unsigned char>(corrupt[corrupt.size() / 2]) ^ 0x5aU);
  EXPECT_FALSE(dictionary.LoadFromPackBytes(corrupt));
  EXPECT_FALSE(dictionary.LoadFromPackBytes(""));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, SetEntryAfterPackMaterializes) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromPackBytes(AutoCorrectDictionary::BuildPack(Fixture())));
  dictionary.SetEntry("notun", "notun");
  std::string value;
  EXPECT_TRUE(dictionary.Lookup("account", value));
  EXPECT_EQ(value, "aZkaunT");
  EXPECT_TRUE(dictionary.Lookup("notun", value));
  EXPECT_EQ(dictionary.Size(), std::size_t{7});
}

SUBORNO_TEST(DictionaryPack, SbdRoundTripAnswersLikeTsv) {
  const std::string sbd = AutoCorrectDictionary::BuildSbd(Fixture());
  EXPECT_EQ(sbd, AutoCorrectDictionary::BuildSbd(Fixture())); // deterministic
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromSbdBytes(sbd));
  ExpectFixtureAnswers(dictionary);
  // Literal rule semantics survive the binary form.
  std::string output;
  EXPECT_TRUE(dictionary.ResolveAutoCorrect("xD", output, true));
  EXPECT_EQ(output, "xD");
  EXPECT_FALSE(dictionary.ResolveAutoCorrect("wifi", output, true));
  EXPECT_EQ(output, "waifai");
}

SUBORNO_TEST(DictionaryPack, SbdMmapFileLoadAndSetEntry) {
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / "suborno_test_autocorrect.sbd";
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const std::string sbd = AutoCorrectDictionary::BuildSbd(Fixture());
    out.write(sbd.data(), static_cast<std::streamsize>(sbd.size()));
  }
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromFile(path.string()));
  ExpectFixtureAnswers(dictionary);
  dictionary.SetEntry("notun", "notun");
  std::string value;
  EXPECT_TRUE(dictionary.Lookup("account", value));
  EXPECT_EQ(value, "aZkaunT");
  EXPECT_TRUE(dictionary.Lookup("notun", value));
  EXPECT_EQ(dictionary.Size(), std::size_t{7});
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

SUBORNO_TEST(DictionaryPack, SbdIdentifiedByMagicNotExtension) {
  // .sbd is shared with unrelated software, so the loader trusts
  // the SBDT0001 magic + version + checksum, not the file name: a
  // renamed image loads, a foreign text file named .sbd refuses.
  const std::filesystem::path renamed =
      std::filesystem::temp_directory_path() / "suborno_test_dictionary.bin";
  const std::filesystem::path foreign =
      std::filesystem::temp_directory_path() / "suborno_test_foreign.sbd";
  {
    std::ofstream out(renamed, std::ios::binary | std::ios::trunc);
    const std::string sbd = AutoCorrectDictionary::BuildSbd(Fixture());
    out.write(sbd.data(), static_cast<std::streamsize>(sbd.size()));
  }
  {
    std::ofstream out(foreign, std::ios::binary | std::ios::trunc);
    out << "not a suborno dictionary\n";
  }
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromFile(renamed.string()));
  ExpectFixtureAnswers(dictionary);
  EXPECT_FALSE(dictionary.LoadFromFile(foreign.string()));
  ExpectFixtureAnswers(dictionary);
  std::error_code ignored;
  std::filesystem::remove(renamed, ignored);
  std::filesystem::remove(foreign, ignored);
}

SUBORNO_TEST(DictionaryPack, MalformedSbdPreservesLastValid) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(Fixture())));
  std::string corrupt = AutoCorrectDictionary::BuildSbd(Fixture());
  corrupt[corrupt.size() / 2] =
      static_cast<char>(static_cast<unsigned char>(corrupt[corrupt.size() / 2]) ^ 0x5aU);
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(corrupt));
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(""));
  // An empty image, an empty value, and unknown flag bits are not
  // version-1 images dictc or the editor can produce.
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(
      AutoCorrectDictionary::BuildSbd(std::span<const AutoCorrectDictionary::SbdEntry>{})));
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(
      std::vector<AutoCorrectDictionary::SbdEntry>{{.key = "wifi", .value = ""}})));
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(
      AutoCorrectDictionary::BuildSbd(std::vector<AutoCorrectDictionary::SbdEntry>{
          {
              .key = "wifi",
              .value = "waifai",
              .flags = 2,
          },
      })));
  EXPECT_FALSE(dictionary.LoadFromFile("/nonexistent/autocorrect.sbd"));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, ShippedTsvSbdDifferential100Percent) {
  AutoCorrectDictionary fromTsv;
  EXPECT_TRUE(fromTsv.LoadFromFile(suborno::test::AssetPath("dictionaries/autocorrect.tsv")));
  AutoCorrectDictionary fromSbd;
  EXPECT_TRUE(fromSbd.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(fromTsv.SnapshotEntries())));
  EXPECT_EQ(fromSbd.Size(), fromTsv.Size());
  EXPECT_EQ(fromSbd.SnapshotEntries(), fromTsv.SnapshotEntries());
  // Every shipped key: exact lookup and ResolveAutoCorrect must be
  // identical between the TSV hash form and the .sbd binary search.
  for (const auto &[key, expected] : fromTsv.SnapshotEntries()) {
    std::string sbdValue;
    std::string tsvValue;
    EXPECT_TRUE(fromSbd.Lookup(key, sbdValue));
    EXPECT_TRUE(fromTsv.Lookup(key, tsvValue));
    EXPECT_EQ(sbdValue, expected);
    EXPECT_EQ(sbdValue, tsvValue);
    std::string sbdOut;
    std::string tsvOut;
    EXPECT_EQ(fromSbd.ResolveAutoCorrect(key, sbdOut, true),
              fromTsv.ResolveAutoCorrect(key, tsvOut, true));
    EXPECT_EQ(sbdOut, tsvOut);
    // Every prefix of every key: top-6 ranking must be identical.
    for (std::size_t length = 1; length < key.size(); ++length) {
      const std::string prefix = key.substr(0, length);
      EXPECT_EQ(fromSbd.FindKeysWithPrefix(prefix, 6), fromTsv.FindKeysWithPrefix(prefix, 6));
    }
  }
  // Misses agree too.
  std::string value;
  EXPECT_FALSE(fromSbd.Lookup("zz-no-such-key", value));
  EXPECT_FALSE(fromTsv.Lookup("zz-no-such-key", value));
  EXPECT_EQ(fromSbd.FindKeysWithPrefix("zz-no", 6), fromTsv.FindKeysWithPrefix("zz-no", 6));
}

SUBORNO_TEST(DictionaryPack, DuplicateAndWeightDifferential) {
  // Duplicate keys: last occurrence wins in the TSV loader and in
  // BuildSbd (dictc refuses duplicates in the shipped source, so a
  // duplicate can only arrive through a user-merged table). Weight
  // and literal flags travel in the .sbd record; ranking order is
  // the documented length-then-lexicographic order in both forms.
  AutoCorrectDictionary fromTsv;
  EXPECT_TRUE(fromTsv.LoadFromTsvString("wifi\toldvalue\t100\n"
                                        "wifi\twaifai\t900\t0\n"
                                        "wireless\twaireles\t10\n"
                                        "win\twin\t500\tliteral\n"
                                        "window\tuindo\t1000\n"));
  EXPECT_EQ(fromTsv.Size(), std::size_t{4});
  const std::vector<AutoCorrectDictionary::SbdEntry> entries = {
      {.key = "wifi", .value = "oldvalue", .weightQ = 26, .flags = 0},
      {.key = "wireless", .value = "waireles", .weightQ = 3, .flags = 0},
      {.key = "wifi", .value = "waifai", .weightQ = 230, .flags = 0},
      {.key = "win", .value = "win", .weightQ = 128, .flags = 1},
      {.key = "window", .value = "uindo", .weightQ = 255, .flags = 0},
  };
  AutoCorrectDictionary fromSbd;
  EXPECT_TRUE(fromSbd.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(entries)));
  EXPECT_EQ(fromSbd.Size(), std::size_t{4});
  EXPECT_EQ(fromSbd.SnapshotEntries(), fromTsv.SnapshotEntries());
  std::string value;
  EXPECT_TRUE(fromSbd.Lookup("wifi", value));
  EXPECT_EQ(value, "waifai"); // last duplicate wins, stable order
  EXPECT_EQ(fromSbd.FindKeysWithPrefix("wi", 6), fromTsv.FindKeysWithPrefix("wi", 6));
  EXPECT_EQ(fromSbd.FindKeysWithPrefix("win", 6), fromTsv.FindKeysWithPrefix("win", 6));
  std::string output;
  EXPECT_TRUE(fromSbd.ResolveAutoCorrect("win", output, true)); // literal
  EXPECT_EQ(output, "win");
}

SUBORNO_TEST(DictionaryPack, CraftedPackTerminalAndEntryRangesRejected) {
  const std::string pack = AutoCorrectDictionary::BuildPack(Fixture());
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromPackBytes(pack));

  const std::uint32_t entryCount = PackU32(pack, 12);
  const std::uint32_t nodeCount = PackU32(pack, 16);
  const std::uint32_t poolCount = PackU32(pack, 20);
  const std::size_t terminalsOffset = PackU32(pack, 32);
  const std::size_t entriesOffset = PackU32(pack, 36);

  // Terminal naming an entry past the entries section was an
  // out-of-bounds read in PackLookup.
  std::string crafted = pack;
  PatchPackU32(crafted, terminalsOffset + 4, entryCount + 1000);
  ResealPack(crafted);
  EXPECT_FALSE(dictionary.LoadFromPackBytes(crafted));

  // Terminal naming a node outside the double array, and a duplicate
  // terminal node breaking the sorted contract of the binary search.
  crafted = pack;
  PatchPackU32(crafted, terminalsOffset, nodeCount + 5);
  ResealPack(crafted);
  EXPECT_FALSE(dictionary.LoadFromPackBytes(crafted));
  crafted = pack;
  PatchPackU32(crafted, terminalsOffset + 8, PackU32(pack, terminalsOffset));
  ResealPack(crafted);
  EXPECT_FALSE(dictionary.LoadFromPackBytes(crafted));

  // Entry value naming a pool string that does not exist.
  crafted = pack;
  PatchPackU32(crafted, entriesOffset + 4, poolCount);
  ResealPack(crafted);
  EXPECT_FALSE(dictionary.LoadFromPackBytes(crafted));

  // A zero-node pack: the walk would read node 0 out of the next
  // section. Header offsets are kept arithmetically consistent.
  crafted = AutoCorrectDictionary::BuildPack({});
  PatchPackU32(crafted, 16, 0);  // nodeCount
  PatchPackU32(crafted, 32, 64); // terminalsOffset
  PatchPackU32(crafted, 36, 64); // entriesOffset
  PatchPackU32(crafted, 40, 64); // poolBlocksOffset
  PatchPackU32(crafted, 44, 64); // poolOffset
  ResealPack(crafted);
  EXPECT_FALSE(dictionary.LoadFromPackBytes(crafted));

  // The last valid dictionary survives every rejected pack.
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, LoaderByteRegularCapsAndTopKClamped) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromTsvString("wifi\twaifai\nwindow\tuindo\n"));

  // A directory is not a regular file: fail closed, keep the rules.
  EXPECT_FALSE(dictionary.LoadFromFile(std::filesystem::temp_directory_path().string()));
  std::string value;
  EXPECT_TRUE(dictionary.Lookup("wifi", value));
  EXPECT_EQ(value, "waifai");

#ifndef _WIN32
  // A FIFO must fail closed instead of blocking the loader on open.
  const std::filesystem::path fifo =
      std::filesystem::temp_directory_path() / "suborno_test_dictionary_fifo";
  std::error_code ignored;
  std::filesystem::remove(fifo, ignored);
  if (::mkfifo(fifo.c_str(), 0600) == 0) {
    EXPECT_FALSE(dictionary.LoadFromFile(fifo.string()));
    std::filesystem::remove(fifo, ignored);
  }
#endif

  // Sparse oversized files exercise the byte caps without writing
  // the bytes: over the 128 MiB binary cap, and a .tsv over the
  // 64 MiB text cap but under the binary cap.
  const std::filesystem::path oversized =
      std::filesystem::temp_directory_path() / "suborno_test_oversized.sbd";
  const std::filesystem::path oversizedTsv =
      std::filesystem::temp_directory_path() / "suborno_test_oversized.tsv";
  for (const auto &[path, size] : {
           std::pair{oversized, (std::uintmax_t{128} * 1024 * 1024) + 1},
           std::pair{oversizedTsv, (std::uintmax_t{64} * 1024 * 1024) + 1},
       }) {
    {
      std::ofstream out(path, std::ios::binary | std::ios::trunc);
      out << "x";
    }
    std::error_code resizeError;
    std::filesystem::resize_file(path, size, resizeError);
    EXPECT_FALSE(resizeError);
    EXPECT_FALSE(dictionary.LoadFromFile(path.string()));
    std::error_code removeError;
    std::filesystem::remove(path, removeError);
  }
  EXPECT_TRUE(dictionary.Lookup("wifi", value));
  EXPECT_EQ(value, "waifai");

  // Unbounded prefix limits clamp to the top-K bound in every
  // storage mode, with identical winners.
  std::string tsv;
  std::unordered_map<std::string, std::string> table;
  for (int i = 0; i < 1100; ++i) {
    const std::string key = "a" + std::to_string(i);
    tsv += key + "\tv" + std::to_string(i) + "\n";
    table.emplace(key, "v" + std::to_string(i));
  }
  constexpr std::size_t kUnbounded = std::numeric_limits<std::size_t>::max();
  AutoCorrectDictionary fromTsv;
  EXPECT_TRUE(fromTsv.LoadFromTsvString(tsv));
  const std::vector<std::string> winners = fromTsv.FindKeysWithPrefix("a", kUnbounded);
  EXPECT_EQ(winners.size(), std::size_t{1024});
  EXPECT_EQ(winners.front(), "a0"); // shortest first, then lexicographic
  AutoCorrectDictionary fromSbd;
  EXPECT_TRUE(fromSbd.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(table)));
  EXPECT_EQ(fromSbd.FindKeysWithPrefix("a", kUnbounded), winners);
  AutoCorrectDictionary fromPack;
  EXPECT_TRUE(fromPack.LoadFromPackBytes(AutoCorrectDictionary::BuildPack(table)));
  EXPECT_EQ(fromPack.FindKeysWithPrefix("a", kUnbounded), winners);
}
