// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/core/common/UpdateInfo.h"
#include "test_framework.h"
#include <cstddef>
#include <cstdint>
using namespace suborno::engine;
SUBORNO_TEST(UpdateInfo, VersionCompare) {
  EXPECT_TRUE(CompareVersions("1.0.8", "1.0.9") < 0);
  EXPECT_TRUE(CompareVersions("1.1.0", "1.0.99") > 0);
  EXPECT_EQ(CompareVersions("v1.0.8", "1.0.8"), 0);
  EXPECT_TRUE(CompareVersions("bad", "1.0.0") < 0);
}
SUBORNO_TEST(UpdateInfo, BanglaDetailsFull) {
  UpdateInfo u;
  u.currentVersion = "1.0.8";
  u.latestVersion = "1.1.0";
  u.sizeBytes = std::uint64_t{12} * 1024 * 1024;
  u.whatsNew = {"নতুন রঙের থিম"};
  u.fixes = {"app বদলালে English হওয়া ঠিক হয়েছে"};
  auto const s = UpdateSummaryBangla(u);
  auto const d = UpdateDetailsBangla(u);
  EXPECT_TRUE(s.contains("1.0.8") && s.contains("1.1.0"));
  EXPECT_TRUE(d.contains("কী কী নতুন"));
  EXPECT_TRUE(d.contains("কী ঠিক হয়েছে"));
  EXPECT_TRUE(d.contains("12 MB"));
  EXPECT_TRUE(d.contains("restart লাগবে না"));
  EXPECT_TRUE(d.contains("settings আর শেখা শব্দ থাকবে"));
  EXPECT_TRUE(d.contains("পরে করলে"));
  EXPECT_TRUE(d.contains("উদাহরণ"));
}
SUBORNO_TEST(UpdateInfo, NotifyRulesAndManifest) {
  UpdateInfo u;
  u.currentVersion = "1.0.8";
  u.latestVersion = "1.0.9";
  EXPECT_TRUE(ShouldNotifyUpdate(u, true, 100, 0));
  EXPECT_FALSE(ShouldNotifyUpdate(u, false, 100, 0));
  EXPECT_FALSE(ShouldNotifyUpdate(u, true, 100, 200));
  u.latestVersion = "1.0.8";
  EXPECT_FALSE(ShouldNotifyUpdate(u, true, 100, 0));
  auto m = ParseUpdateManifest("version=1.2.0\nsize=5242880\nnew=নতুন থিম\nfix=বাংলা ঠিক হয়েছে\n");
  EXPECT_TRUE(m.has_value());
  if (m.has_value()) {
    EXPECT_EQ(m->latestVersion, std::string("1.2.0"));
    EXPECT_EQ(m->whatsNew.size(), std::size_t{1});
    EXPECT_EQ(m->fixes.size(), std::size_t{1});
  }
  EXPECT_FALSE(ParseUpdateManifest("size=1\n").has_value());
}
SUBORNO_TEST(UpdateInfo, GitHubReleaseJson) {
  auto m = ParseGitHubReleaseJson(
      "{\"tag_name\":\"v1.1.0\",\"body\":\"নতুন থিম\\n- app বদলালে English ঠিক\","
      "\"assets\":[{\"size\":12582912,\"browser_download_url\":\"https://example.invalid/"
      "s.exe\"}]}");
  EXPECT_TRUE(m.has_value());
  if (m.has_value()) {
    EXPECT_EQ(m->latestVersion, std::string("v1.1.0"));
    EXPECT_EQ(m->sizeBytes, std::uint64_t{12582912});
    EXPECT_TRUE(m->downloadUrl.starts_with("https://"));
  }
  EXPECT_FALSE(ParseGitHubReleaseJson("{}").has_value());
}
