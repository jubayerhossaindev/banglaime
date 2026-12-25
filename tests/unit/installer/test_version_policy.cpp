// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
#include "VersionPolicy.h"
#include "test_framework.h"

using suborno::installer::IsDowngradeVersion;
using suborno::installer::IsLegacyMigrationVersion;
using suborno::installer::ParseVersion;

SUBORNO_TEST(VersionPolicy, Legacy108MigratesTo010WithoutDowngradeBlock) {
  EXPECT_TRUE(IsLegacyMigrationVersion(L"1.0.8", L"0.1.0"));
  EXPECT_TRUE(IsLegacyMigrationVersion(L"1.0.8.0", L"0.1.0"));
  EXPECT_FALSE(IsDowngradeVersion(L"1.0.8", L"0.1.0"));
}

SUBORNO_TEST(VersionPolicy, OtherNewerVersionsStillDowngrade) {
  EXPECT_TRUE(IsDowngradeVersion(L"0.2.0", L"0.1.0"));
  EXPECT_TRUE(IsDowngradeVersion(L"1.0.9", L"0.1.0"));
  EXPECT_TRUE(IsDowngradeVersion(L"2.0.0", L"0.1.0"));
  EXPECT_FALSE(IsLegacyMigrationVersion(L"1.0.9", L"0.1.0"));
}

SUBORNO_TEST(VersionPolicy, SameOlderAndFreshAreNotDowngrade) {
  EXPECT_FALSE(IsDowngradeVersion(L"", L"0.1.0"));
  EXPECT_FALSE(IsDowngradeVersion(L"0.1.0", L"0.1.0"));
  EXPECT_FALSE(IsDowngradeVersion(L"0.0.9", L"0.1.0"));
}

SUBORNO_TEST(VersionPolicy, UnparseableRecordedVersionIsDowngradeRisk) {
  EXPECT_TRUE(IsDowngradeVersion(L"unknown", L"0.1.0"));
  EXPECT_TRUE(IsDowngradeVersion(L"1.0.8.0.1", L"0.1.0"));
  EXPECT_FALSE(ParseVersion(L"9999999999").valid);
  EXPECT_TRUE(ParseVersion(L"0.1.0").valid);
}
