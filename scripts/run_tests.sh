#!/usr/bin/env bash
set -euo pipefail

# Direct g++ -std=c++23 -Werror verification of the portable engine and test suite.
# This mirrors the canonical CMake linux-tests preset without requiring CMake.
# The test framework (test_framework.h / test_main.cpp) is generated here because
# CMake normally emits it at configure time.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/tests"
SRC_CORE="$ROOT_DIR/src/core"

mkdir -p "$BUILD_DIR"

cat > "$BUILD_DIR/test_framework.h" <<'EOF'
#pragma once
#include <chrono>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace suborno::test {
struct TestCase { std::string suite; std::string name; std::function<void()> fn; };
inline std::vector<TestCase>& Registry() { static std::vector<TestCase> cases; return cases; }
struct Registrar {
  Registrar(const char* suite, const char* name, std::function<void()> fn) {
    Registry().push_back({suite, name, std::move(fn)});
  }
};
struct Failure : std::runtime_error { using std::runtime_error::runtime_error; };
#define SUBORNO_TEST(suite, name) \
  static void TestFn_##suite##_##name(); \
  static ::suborno::test::Registrar Reg_##suite##_##name(#suite, #name, TestFn_##suite##_##name); \
  static void TestFn_##suite##_##name()
#define EXPECT_EQ(actual, expected) do { \
  const auto& actualValue = (actual); const auto& expectedValue = (expected); \
  if (!(actualValue == expectedValue)) throw ::suborno::test::Failure("EXPECT_EQ failed"); \
} while (false)
#define EXPECT_TRUE(condition) do { \
  if (!(condition)) throw ::suborno::test::Failure("EXPECT_TRUE failed"); \
} while (false)
#define EXPECT_FALSE(condition) EXPECT_TRUE(!(condition))
inline std::string AssetPath(const std::string& relative) {
#ifdef SUBORNO_ASSETS_DIR
  return std::string(SUBORNO_ASSETS_DIR) + "/" + relative;
#else
  return "resources/" + relative;
#endif
}
}
EOF

cat > "$BUILD_DIR/test_main.cpp" <<'EOF'
#include "test_framework.h"
int main() {
  int passed = 0;
  int failed = 0;
  for (const auto& test : suborno::test::Registry()) {
    try {
      test.fn();
      ++passed;
    } catch (const std::exception& error) {
      ++failed;
      std::cerr << "[FAIL] " << test.suite << "::" << test.name
                << " -> " << error.what() << "\n";
    }
  }
  std::cout << "Passed=" << passed << " Failed=" << failed << "\n";
  return failed == 0 ? 0 : 1;
}
EOF

ENGINE_SOURCES=(
  "$SRC_CORE/unicode/Unicode.cpp"
  "$SRC_CORE/unicode/Normalization.cpp"
  "$SRC_CORE/unicode/GraphemeProcessor.cpp"
  "$SRC_CORE/phonetic/Dictionary.cpp"
  "$SRC_CORE/phonetic/BornoPhonetic.cpp"
  "$SRC_CORE/phonetic/AvroPhonetic.cpp"
  "$SRC_CORE/phonetic/KhiproEngine.cpp"
  "$SRC_CORE/phonetic/ImeEngine.cpp"
  "$SRC_CORE/layouts/FixedLayouts.cpp"
  "$SRC_CORE/composition/CompositionEngine.cpp"
  "$SRC_CORE/composition/CompositionProcessor.cpp"
  "$SRC_CORE/keyboard/KeyboardEngine.cpp"
  "$SRC_CORE/keyboard/KeyboardMapper.cpp"
  "$SRC_CORE/bengali/BengaliProcessor.cpp"
  "$SRC_CORE/layouts/LayoutEngine.cpp"
  "$SRC_CORE/conversion/TextConverter.cpp"
  "$SRC_CORE/conversion/EncodingConverter.cpp"
)

TEST_SOURCES=(
  "$ROOT_DIR/tests/unit/phonetic/test_avro_phonetic.cpp"
  "$ROOT_DIR/tests/unit/phonetic/test_avro_upstream_differential.cpp"
  "$ROOT_DIR/tests/unit/phonetic/test_borno_phonetic.cpp"
  "$ROOT_DIR/tests/unit/phonetic/test_khipro.cpp"
  "$ROOT_DIR/tests/unit/phonetic/test_khipro_upstream_differential.cpp"
  "$ROOT_DIR/tests/upstream_reference/khipro/mim_engine.cpp"
  "$ROOT_DIR/tests/unit/unicode/test_unicode.cpp"
  "$ROOT_DIR/tests/unit/layouts/test_fixed_layouts.cpp"
  "$ROOT_DIR/tests/unit/composition/test_composition.cpp"
  "$ROOT_DIR/tests/integration/test_ime_engine.cpp"
  "$ROOT_DIR/tests/integration/test_golden_corpus.cpp"
)

g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror \
  -DSUBORNO_ASSETS_DIR="\"$(pwd)/resources\"" \
  -I "$BUILD_DIR" \
  -I "$ROOT_DIR/tests" \
  -I "$SRC_CORE" \
  -I "$SRC_CORE/phonetic" \
  -I "$SRC_CORE/common" \
  -I "$SRC_CORE/unicode" \
  -I "$SRC_CORE/layouts" \
  -I "$SRC_CORE/composition" \
  -I "$SRC_CORE/keyboard" \
  -I "$SRC_CORE/bengali" \
  -I "$SRC_CORE/conversion" \
  "${ENGINE_SOURCES[@]}" \
  "${TEST_SOURCES[@]}" \
  "$BUILD_DIR/test_main.cpp" \
  -o "$BUILD_DIR/suborno_tests"

"$BUILD_DIR/suborno_tests"
