// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "../../../src/platform/windows/tsf/SettingsTransaction.h"
#include "test_framework.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

// In-memory stand-in for the registry: name -> persisted value, with
// injectable failures so the transaction rollback can be exercised on any
// platform (BUG-027).
struct FakeStore {
  std::map<std::string, int> values;
  std::string failApplyOn;
  std::string failSnapshotOn;
  std::vector<std::string> restoreOrder;
};

struct Entry {
  std::string name;
  int value = 0;
};

bool RunTransaction(FakeStore &store, const std::vector<Entry> &entries) {
  return suborno::tsf::ApplySettingsTransaction<Entry, int>(
      entries,
      [&store](const Entry &entry, std::optional<int> &out) {
        if (entry.name == store.failSnapshotOn) {
          return false;
        }
        const auto it = store.values.find(entry.name);
        out = it == store.values.end() ? std::nullopt : std::optional<int>(it->second);
        return true;
      },
      [&store](const Entry &entry) {
        if (entry.name == store.failApplyOn) {
          return false;
        }
        store.values[entry.name] = entry.value;
        return true;
      },
      [&store](const Entry &entry, const std::optional<int> &snapshot) {
        store.restoreOrder.push_back(entry.name);
        if (snapshot.has_value()) {
          store.values[entry.name] = *snapshot;
        } else {
          store.values.erase(entry.name);
        }
        return true;
      });
}

} // namespace

SUBORNO_TEST(SettingsTransaction, AllWritesAppliedOnSuccess) {
  FakeStore store;
  store.values = {{"a", 1}, {"b", 2}};
  EXPECT_TRUE(RunTransaction(
      store, {{.name = "a", .value = 10}, {.name = "b", .value = 20}, {.name = "c", .value = 30}}));
  EXPECT_EQ(store.values.at("a"), 10);
  EXPECT_EQ(store.values.at("b"), 20);
  EXPECT_EQ(store.values.at("c"), 30);
  EXPECT_TRUE(store.restoreOrder.empty());
}

SUBORNO_TEST(SettingsTransaction, MidWriteFailureRollsBackEveryWrittenValue) {
  FakeStore store;
  store.values = {{"a", 1}, {"b", 2}, {"c", 3}};
  store.failApplyOn = "c";
  EXPECT_FALSE(RunTransaction(store, {
                                         {.name = "a", .value = 10},
                                         {.name = "b", .value = 20},
                                         {.name = "c", .value = 30},
                                         {.name = "d", .value = 40},
                                     }));
  // Nothing from the failed save remains: written values are back to the
  // previous state and the entry after the failure was never written.
  EXPECT_EQ(store.values.at("a"), 1);
  EXPECT_EQ(store.values.at("b"), 2);
  EXPECT_EQ(store.values.at("c"), 3);
  EXPECT_FALSE(store.values.contains("d"));
  // Rollback runs in reverse order, including the failed entry itself.
  EXPECT_EQ(store.restoreOrder.size(), std::size_t{3});
  EXPECT_EQ(store.restoreOrder.at(0), "c");
  EXPECT_EQ(store.restoreOrder.at(1), "b");
  EXPECT_EQ(store.restoreOrder.at(2), "a");
}

SUBORNO_TEST(SettingsTransaction, RollbackRemovesValuesThatDidNotExistBefore) {
  FakeStore store;
  store.values = {{"a", 1}};
  store.failApplyOn = "c";
  EXPECT_FALSE(RunTransaction(
      store, {{.name = "a", .value = 10}, {.name = "b", .value = 20}, {.name = "c", .value = 30}}));
  EXPECT_EQ(store.values.at("a"), 1);
  EXPECT_FALSE(store.values.contains("b"));
  EXPECT_FALSE(store.values.contains("c"));
}

SUBORNO_TEST(SettingsTransaction, SnapshotFailureAbortsBeforeAnyWrite) {
  FakeStore store;
  store.values = {{"a", 1}, {"b", 2}};
  store.failSnapshotOn = "b";
  EXPECT_FALSE(RunTransaction(store, {{.name = "a", .value = 10}, {.name = "b", .value = 20}}));
  EXPECT_EQ(store.values.at("a"), 1);
  EXPECT_EQ(store.values.at("b"), 2);
  EXPECT_TRUE(store.restoreOrder.empty());
}
