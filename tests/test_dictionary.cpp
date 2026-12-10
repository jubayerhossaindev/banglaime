// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "../src/engine/Dictionary.h"

using suborno::engine::AutoCorrectDictionary;

SUBORNO_TEST(Dictionary, AcceptsValidStringObjectAndUnicodeEscapes) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromJsonString(
      R"({"hello":"বাংলা","literal":"xD","emoji":"\uD83D\uDE00","newline":"a\nb"})"));

  std::string value;
  EXPECT_TRUE(dictionary.Lookup("hello", value));
  EXPECT_EQ(value, "বাংলা");
  EXPECT_TRUE(dictionary.Lookup("literal", value));
  EXPECT_EQ(value, "xD");
  EXPECT_TRUE(dictionary.Lookup("emoji", value));
  EXPECT_EQ(value, "😀");
  EXPECT_TRUE(dictionary.Lookup("newline", value));
  EXPECT_EQ(value, std::string("a\nb"));
}

SUBORNO_TEST(Dictionary, RejectsMalformedEscapesAndPreservesPreviousData) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromJsonString(R"({"stable":"value"})"));

  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"bad":"\q"})"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"bad":"\x41"})"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"bad":"\uD83D"})"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"bad":"\uDE00"})"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"bad":"\uD83D\u0041"})"));

  std::string value;
  EXPECT_TRUE(dictionary.Lookup("stable", value));
  EXPECT_EQ(value, "value");
  EXPECT_EQ(dictionary.Size(), size_t(1));
}

SUBORNO_TEST(Dictionary, RejectsInvalidUtf8AndPreservesPreviousData) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromJsonString(R"({"stable":"বাংলা"})"));

  const std::string overlongUtf8{static_cast<char>(0xC0), static_cast<char>(0xAF)};
  const std::string surrogateUtf8{
      static_cast<char>(0xED), static_cast<char>(0xA0), static_cast<char>(0x80)};
  const std::string truncatedUtf8{static_cast<char>(0xE2), static_cast<char>(0x82)};
  const std::string jsonPrefix = R"({"bad":")";
  const std::string jsonSuffix = R"("})";
  EXPECT_FALSE(dictionary.LoadFromJsonString(jsonPrefix + overlongUtf8 + jsonSuffix));
  EXPECT_FALSE(dictionary.LoadFromJsonString(jsonPrefix + surrogateUtf8 + jsonSuffix));
  EXPECT_FALSE(dictionary.LoadFromJsonString(jsonPrefix + truncatedUtf8 + jsonSuffix));

  std::string value;
  EXPECT_TRUE(dictionary.Lookup("stable", value));
  EXPECT_EQ(value, "বাংলা");
  EXPECT_EQ(dictionary.Size(), size_t(1));
}

SUBORNO_TEST(Dictionary, RejectsUnescapedControlCharacters) {
  AutoCorrectDictionary dictionary;
  const std::string jsonWithNewline = R"({"bad":"first
second"})";
  EXPECT_FALSE(dictionary.LoadFromJsonString(jsonWithNewline));
  EXPECT_FALSE(dictionary.IsLoaded());
}

SUBORNO_TEST(Dictionary, RejectsTrailingCommasAndTrailingGarbage) {
  AutoCorrectDictionary dictionary;
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"key":"value",})"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"key":"value"} trailing)"));
  EXPECT_FALSE(dictionary.LoadFromJsonString(R"({"key":"value"}{})"));
  EXPECT_FALSE(dictionary.IsLoaded());
}

SUBORNO_TEST(Dictionary, EmptyObjectClearsEntriesAndAllowsOnlyWhitespaceAfterRoot) {
  AutoCorrectDictionary dictionary;
  EXPECT_TRUE(dictionary.LoadFromJsonString(R"({"old":"entry"})"));
  EXPECT_TRUE(dictionary.LoadFromJsonString(" { } \t\r\n "));
  EXPECT_TRUE(dictionary.IsLoaded());
  EXPECT_EQ(dictionary.Size(), size_t(0));
  std::string value;
  EXPECT_FALSE(dictionary.Lookup("old", value));
}
