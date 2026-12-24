// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Dictionary.h"
#include "test_framework.h"

#include <cstddef>
#include <string>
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
