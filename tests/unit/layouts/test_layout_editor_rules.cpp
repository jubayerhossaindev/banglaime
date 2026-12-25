// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "Dictionary.h"
#include "test_framework.h"

#include <cstddef>
#include <string>
#include <vector>

// BUG-015: the Layout Editor window itself needs Windows, but its negative
// paths rest on this portable contract: a malformed existing dictionary must be
// rejected without discarding the last valid dictionary, and a merged rule
// set must round-trip through JSON before the file is replaced.

using suborno::engine::AutoCorrectDictionary;

namespace {

void LoadFixture(AutoCorrectDictionary &dictionary) {
  EXPECT_TRUE(dictionary.LoadFromJsonString(R"json({"wifi":"waifai","xD":"xD"})json"));
}

void ExpectPreserved(AutoCorrectDictionary &dictionary) {
  std::string value;
  EXPECT_TRUE(dictionary.IsLoaded());
  EXPECT_EQ(dictionary.Size(), std::size_t{2});
  EXPECT_TRUE(dictionary.Lookup("wifi", value));
  EXPECT_EQ(value, "waifai");
}

} // namespace

SUBORNO_TEST(LayoutEditorRules, MalformedJsonVariantsPreserveLastValidDictionary) {
  const std::vector<std::string> malformed = {
      "",
      "   \n\t ",
      "[]",
      R"json({"a":1})json",             // non-string value
      R"json({"a":})json",              // missing value
      R"json({"a":"b",})json",          // trailing comma
      R"json({,"a":"b"})json",          // leading comma
      R"json({"a":"b",,"c":"d"})json",  // doubled comma
      R"json({"a" "b"})json",           // missing colon
      R"json({"a":"b" "c":"d"})json",   // missing comma
      R"json({"a":"b")json",            // unterminated object
      R"json({"a":"b})json",            // unterminated string
      R"json({a:"b"})json",             // unquoted key
      R"json({"a":"\ud800"})json",      // lone high surrogate
      R"json({"a":"\udc00"})json",      // lone low surrogate
      R"json({"a":"\u00xz"})json",      // invalid hex escape
      "{\"a\":\"b\x01\"}",              // raw control character in string
      R"json({"a":"b"} {"c":"d"})json", // trailing second object
  };
  for (const std::string &json : malformed) {
    AutoCorrectDictionary dictionary;
    LoadFixture(dictionary);
    EXPECT_FALSE(dictionary.LoadFromJsonString(json));
    ExpectPreserved(dictionary);
  }
}

SUBORNO_TEST(LayoutEditorRules, EmptyObjectLoadsAsEmptyDictionary) {
  AutoCorrectDictionary dictionary;
  LoadFixture(dictionary);
  EXPECT_TRUE(dictionary.LoadFromJsonString("{}"));
  EXPECT_TRUE(dictionary.IsLoaded());
  EXPECT_EQ(dictionary.Size(), std::size_t{0});
  std::string value;
  EXPECT_FALSE(dictionary.Lookup("wifi", value));
}

SUBORNO_TEST(LayoutEditorRules, MissingFilePreservesLastValidDictionary) {
  AutoCorrectDictionary dictionary;
  LoadFixture(dictionary);
  EXPECT_FALSE(dictionary.LoadFromFile("/nonexistent/suborno/autocorrect.sbd"));
  ExpectPreserved(dictionary);
}

SUBORNO_TEST(LayoutEditorRules, SetEntryOverwritesAndSnapshotIsIsolated) {
  AutoCorrectDictionary dictionary;
  LoadFixture(dictionary);
  dictionary.SetEntry("wifi", "wai-fai");
  dictionary.SetEntry("newrule", "নতুন");
  std::string value;
  EXPECT_TRUE(dictionary.Lookup("wifi", value));
  EXPECT_EQ(value, "wai-fai");
  EXPECT_EQ(dictionary.Size(), std::size_t{3});

  auto snapshot = dictionary.SnapshotEntries();
  snapshot["wifi"] = "mutated";
  snapshot.erase("newrule");
  EXPECT_TRUE(dictionary.Lookup("wifi", value));
  EXPECT_EQ(value, "wai-fai");
  EXPECT_TRUE(dictionary.Lookup("newrule", value));
}

SUBORNO_TEST(LayoutEditorRules, MergedRuleRoundTripsThroughJson) {
  // Mirrors SaveCustomRule: merge into a snapshot, serialize, re-parse, and
  // verify the exact persisted value before replacing the user's file.
  AutoCorrectDictionary base;
  LoadFixture(base);
  auto merged = base.SnapshotEntries();
  merged["amar"] = "আমার";
  merged["wifi"] = "ওয়াইফাই";

  std::string json = "{";
  bool first = true;
  for (const auto &[key, val] : merged) {
    if (!first) {
      json += ',';
    }
    first = false;
    json += '"';
    json += key;
    json += "\":\"";
    json += val;
    json += '"';
  }
  json += '}';

  AutoCorrectDictionary verified;
  EXPECT_TRUE(verified.LoadFromJsonString(json));
  std::string value;
  EXPECT_TRUE(verified.Lookup("amar", value));
  EXPECT_EQ(value, "আমার");
  EXPECT_TRUE(verified.Lookup("wifi", value));
  EXPECT_EQ(value, "ওয়াইফাই");
  EXPECT_EQ(verified.Size(), std::size_t{3});
}

SUBORNO_TEST(LayoutEditorRules, ResolveAutoCorrectDisabledAndLiteral) {
  AutoCorrectDictionary dictionary;
  LoadFixture(dictionary);
  std::string output;
  // Disabled: input passes through untouched even when a rule exists.
  EXPECT_FALSE(dictionary.ResolveAutoCorrect("wifi", output, false));
  EXPECT_EQ(output, "wifi");
  // Literal rule (key == value) reports passthrough.
  EXPECT_TRUE(dictionary.ResolveAutoCorrect("xD", output, true));
  EXPECT_EQ(output, "xD");
  // Unknown word passes through as itself.
  EXPECT_FALSE(dictionary.ResolveAutoCorrect("unknown", output, true));
  EXPECT_EQ(output, "unknown");
}

SUBORNO_TEST(LayoutEditorRules, ClearDropsEntriesAndLoadedFlag) {
  AutoCorrectDictionary dictionary;
  LoadFixture(dictionary);
  dictionary.Clear();
  EXPECT_FALSE(dictionary.IsLoaded());
  EXPECT_EQ(dictionary.Size(), std::size_t{0});
  std::string value;
  EXPECT_FALSE(dictionary.Lookup("wifi", value));
}

SUBORNO_TEST(LayoutEditorRules, DuplicateRuleUpdatesExistingValue) {
  // BUG-023 specification: adding a rule whose Roman key already
  // exists updates that rule in place (last value wins). It is not
  // rejected, and it must not create a duplicate JSON key. This is
  // the behavior SaveCustomRule implements (mergedEntries[key] = val)
  // and the UI surface manifest now names "update-duplicate-rule".
  AutoCorrectDictionary dictionary;
  LoadFixture(dictionary);
  const std::size_t sizeBefore = dictionary.Size();

  dictionary.SetEntry("wifi", "ওয়াইফাই");
  std::string value;
  EXPECT_TRUE(dictionary.Lookup("wifi", value));
  EXPECT_EQ(value, "ওয়াইফাই");
  EXPECT_EQ(dictionary.Size(), sizeBefore);

  // The merged snapshot the editor serializes keeps exactly one entry
  // for the duplicated key, carrying the newest value.
  auto merged = dictionary.SnapshotEntries();
  merged["wifi"] = "waifai-updated";
  EXPECT_EQ(merged.size(), sizeBefore);
  EXPECT_EQ(merged.at("wifi"), "waifai-updated");
}
