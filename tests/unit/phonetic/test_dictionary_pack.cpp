// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Dictionary.h"
#include "test_framework.h"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

// ac.json replacement: ac.tsv is the source of truth and the SUBAC001
// double-array pack is the runtime form. These tests pin the contract
// that all three forms answer identically, and that a malformed TSV or
// pack never discards the last valid dictionary.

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

SUBORNO_TEST(DictionaryPack, PackRoundTripAnswersLikeJson) {
  const std::string pack = AutoCorrectDictionary::BuildPack(Fixture());
  EXPECT_EQ(pack, AutoCorrectDictionary::BuildPack(Fixture())); // deterministic
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromPackBytes(pack));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, ShippedTsvMatchesShippedJson) {
  AutoCorrectDictionary fromJson;
  AutoCorrectDictionary fromTsv;
  EXPECT_TRUE(fromJson.LoadFromFile(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(fromTsv.LoadFromFile(suborno::test::AssetPath("dictionaries/ac.tsv")));
  EXPECT_EQ(fromTsv.Size(), fromJson.Size());
  EXPECT_EQ(fromTsv.SnapshotEntries(), fromJson.SnapshotEntries());
  AutoCorrectDictionary fromPack;
  EXPECT_TRUE(
      fromPack.LoadFromPackBytes(AutoCorrectDictionary::BuildPack(fromTsv.SnapshotEntries())));
  EXPECT_EQ(fromPack.SnapshotEntries(), fromJson.SnapshotEntries());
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

SUBORNO_TEST(DictionaryPack, SbdRoundTripAnswersLikeJson) {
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

SUBORNO_TEST(DictionaryPack, MalformedSbdPreservesLastValid) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(Fixture())));
  std::string corrupt = AutoCorrectDictionary::BuildSbd(Fixture());
  corrupt[corrupt.size() / 2] =
      static_cast<char>(static_cast<unsigned char>(corrupt[corrupt.size() / 2]) ^ 0x5aU);
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(corrupt));
  EXPECT_FALSE(dictionary.LoadFromSbdBytes(""));
  EXPECT_FALSE(dictionary.LoadFromFile("/nonexistent/autocorrect.sbd"));
  ExpectFixtureAnswers(dictionary);
}

SUBORNO_TEST(DictionaryPack, ShippedTsvSbdMatchesShippedJson) {
  AutoCorrectDictionary fromJson;
  AutoCorrectDictionary fromTsv;
  EXPECT_TRUE(fromJson.LoadFromFile(suborno::test::AssetPath("dictionaries/ac.json")));
  EXPECT_TRUE(fromTsv.LoadFromFile(suborno::test::AssetPath("dictionaries/ac.tsv")));
  AutoCorrectDictionary fromSbd;
  EXPECT_TRUE(fromSbd.LoadFromSbdBytes(AutoCorrectDictionary::BuildSbd(fromTsv.SnapshotEntries())));
  EXPECT_EQ(fromSbd.Size(), fromJson.Size());
  EXPECT_EQ(fromSbd.SnapshotEntries(), fromJson.SnapshotEntries());
  // Every shipped key answers through binary search, and a prefix
  // range agrees with the hash-table form.
  for (const auto &[key, expected] : fromJson.SnapshotEntries()) {
    std::string value;
    EXPECT_TRUE(fromSbd.Lookup(key, value));
    EXPECT_EQ(value, expected);
  }
  EXPECT_EQ(fromSbd.FindKeysWithPrefix("a", 10), fromJson.FindKeysWithPrefix("a", 10));
}
