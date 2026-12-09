// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace suborno::test {

struct TestCase {
  std::string suite;
  std::string name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& Registry() {
  static std::vector<TestCase> cases;
  return cases;
}

struct Registrar {
  Registrar(const char* suite, const char* name, std::function<void()> fn) {
    Registry().push_back({suite, name, std::move(fn)});
  }
};

struct Failure : std::runtime_error {
  using std::runtime_error::runtime_error;
};

#define SUBORNO_TEST(suite, name)                                                     \
  static void TestFn_##suite##_##name();                                              \
  static ::suborno::test::Registrar Reg_##suite##_##name(#suite, #name,               \
                                                         TestFn_##suite##_##name);    \
  static void TestFn_##suite##_##name()

template <typename A, typename E>
inline std::string FormatEqFailure(const char* file, int line, const A& a, const E& e) {
  std::ostringstream oss;
  oss << file << ":" << line << " EXPECT_EQ failed";
  if constexpr (requires { oss << a << e; }) {
    oss << ": actual=[" << a << "] expected=[" << e << "]";
  }
  return oss.str();
}

#define EXPECT_EQ(actual, expected)                                                   \
  do {                                                                                \
    const auto& a_ = (actual);                                                        \
    const auto& e_ = (expected);                                                      \
    if (!(a_ == e_)) {                                                                \
      throw ::suborno::test::Failure(                                                 \
          ::suborno::test::FormatEqFailure(__FILE__, __LINE__, a_, e_));              \
    }                                                                                 \
  } while (false)

#define EXPECT_TRUE(cond)                                                             \
  do {                                                                                \
    if (!(cond)) {                                                                    \
      std::ostringstream oss_;                                                        \
      oss_ << __FILE__ << ":" << __LINE__ << " EXPECT_TRUE failed: " #cond;           \
      throw ::suborno::test::Failure(oss_.str());                                     \
    }                                                                                 \
  } while (false)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

inline std::string AssetPath(const std::string& rel) {
#ifdef SUBORNO_ASSETS_DIR
  return std::string(SUBORNO_ASSETS_DIR) + "/" + rel;
#else
  return std::string("assets/") + rel;
#endif
}

}  // namespace suborno::test
