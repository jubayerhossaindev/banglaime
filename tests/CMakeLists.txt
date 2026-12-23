file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_framework.h" [=[
#pragma once
#include <chrono>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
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
  // noexcept: a namespace-scope Registrar must not throw during static
  // initialization (cert-err58-cpp). Registration failure (allocation)
  // is fatal rather than silently dropping a test.
  Registrar(const char* suite, const char* name, std::function<void()> fn) noexcept {
    try {
      Registry().push_back(TestCase{.suite = suite, .name = name, .fn = std::move(fn)});
    } catch (...) {
      std::terminate();
    }
  }
};
struct Failure : std::runtime_error {
  using std::runtime_error::runtime_error;
};
inline void ExpectTrue(bool condition, const char* message) {
  if (!condition) {
    throw Failure(message);
  }
}
template <typename Actual, typename Expected>
void ExpectEq(const Actual& actual, const Expected& expected) {
  if (!(actual == expected)) {
    throw Failure("EXPECT_EQ failed");
  }
}
#define SUBORNO_TEST(suite, name) \
  static void TestFn_##suite##_##name(); \
  static const ::suborno::test::Registrar Reg_##suite##_##name(#suite, #name, TestFn_##suite##_##name); \
  static void TestFn_##suite##_##name()
#define EXPECT_EQ(actual, expected) ::suborno::test::ExpectEq((actual), (expected))
#define EXPECT_TRUE(condition) \
  ::suborno::test::ExpectTrue(static_cast<bool>(condition), "EXPECT_TRUE failed")
#define EXPECT_FALSE(condition) \
  ::suborno::test::ExpectTrue(!static_cast<bool>(condition), "EXPECT_FALSE failed")
inline std::string AssetPath(const std::string& relative) {
#ifdef SUBORNO_ASSETS_DIR
  return std::string(SUBORNO_ASSETS_DIR) + "/" + relative;
#else
  return "resources/" + relative;
#endif
}
}
]=])

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_main.cpp" [=[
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
]=])

add_executable(suborno_tests
  "${CMAKE_CURRENT_BINARY_DIR}/test_main.cpp"
  unit/phonetic/test_avro_phonetic.cpp
  unit/phonetic/test_avro_golden.cpp
  unit/phonetic/test_borno_phonetic.cpp
  unit/phonetic/test_borno_golden.cpp
  unit/phonetic/test_khipro.cpp
  unit/phonetic/test_khipro_golden.cpp
  unit/phonetic/test_khipro_golden_keyspace.cpp
  unit/phonetic/test_autocorrect_stub.cpp
  unit/unicode/test_unicode.cpp
  unit/layouts/test_fixed_layouts.cpp
  unit/layouts/test_fixed_layouts_golden.cpp
  unit/composition/test_composition.cpp
  unit/settings/test_settings_transaction.cpp
  unit/settings/test_settings_persistence.cpp
  unit/layouts/test_layout_editor_rules.cpp
  unit/layouts/test_us_qwerty_key.cpp
  unit/theme/test_theme_contrast.cpp
  unit/com/test_com_ptr.cpp
  unit/phonetic/test_suggestion_engine.cpp
  integration/test_ime_engine.cpp
  integration/test_golden_corpus.cpp
)

target_link_libraries(suborno_tests PRIVATE suborno_engine)
target_include_directories(suborno_tests PRIVATE
  "${CMAKE_CURRENT_BINARY_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  # Suborno's own test support headers (e.g. the autocorrect stub the
  # remaining reference headers include by bare file name).
  "${CMAKE_CURRENT_SOURCE_DIR}/support"
  "${CMAKE_SOURCE_DIR}/src/platform/windows"
)
# Reference-oracle headers (tests/upstream_reference/) are pinned upstream
# copies, not Suborno code: expose them as SYSTEM includes so clang-tidy
# (SystemHeaders off) and compiler warnings skip them, matching the
# clang-format exclusion in static-analysis.yml. Differential tests include
# them by bare file name.
target_include_directories(suborno_tests SYSTEM PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/upstream_reference"
)
target_compile_definitions(suborno_tests PRIVATE
  SUBORNO_ASSETS_DIR="${CMAKE_SOURCE_DIR}/resources"
  SUBORNO_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)
suborno_configure_cpp_target(suborno_tests)
suborno_enable_sanitizers(suborno_tests)
suborno_enable_coverage(suborno_tests)
add_test(NAME SubornoUnitAndRegression COMMAND suborno_tests)

# Held-out suggestion evaluation harness (manual; not a CTest gate).
add_executable(suborno_suggestion_eval eval/eval_suggestion.cpp)
add_executable(suborno_pack_lexicon eval/pack_lexicon.cpp)
target_link_libraries(suborno_pack_lexicon PRIVATE suborno_engine)
suborno_configure_cpp_target(suborno_pack_lexicon)
target_link_libraries(suborno_suggestion_eval PRIVATE suborno_engine)
suborno_configure_cpp_target(suborno_suggestion_eval)

add_subdirectory(portable-layout)

add_test(
  NAME engine_platform_independence
  COMMAND "${CMAKE_COMMAND}"
    "-DENGINE_ROOT=${CMAKE_SOURCE_DIR}/src/core"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/architecture/architecture_boundaries.cmake"
)

if(SUBORNO_BUILD_FUZZERS)
  file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/fuzz_corpus/"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/fuzz_corpus"
  )

  target_compile_options(suborno_engine PRIVATE
    -fsanitize=fuzzer-no-link,address,undefined
    -fno-omit-frame-pointer
  )
  target_link_options(suborno_tests PRIVATE -fsanitize=address,undefined)

  add_executable(suborno_engine_fuzzer fuzz/fuzz_engine.cpp)
  target_link_libraries(suborno_engine_fuzzer PRIVATE suborno_engine)
  target_compile_options(suborno_engine_fuzzer PRIVATE
    -fsanitize=fuzzer-no-link,address,undefined
    -fno-omit-frame-pointer
  )
  target_link_options(suborno_engine_fuzzer PRIVATE
    -fsanitize=fuzzer,address,undefined
  )
  suborno_configure_cpp_target(suborno_engine_fuzzer)
  add_test(NAME suborno_engine_fuzz_smoke
    COMMAND suborno_engine_fuzzer
      -runs=64
      -max_len=64
      -timeout=5
      -verbosity=0
      "${CMAKE_CURRENT_BINARY_DIR}/fuzz_corpus"
  )
  set_tests_properties(suborno_engine_fuzz_smoke PROPERTIES TIMEOUT 45)
endif()

if(WIN32)
  add_executable(suborno_tsf_input_smoke
    windows/windows_tsf_input_smoke.cpp
    "${CMAKE_SOURCE_DIR}/src/platform/windows/tsf/Globals.cpp"
  )
  target_include_directories(suborno_tsf_input_smoke PRIVATE
    "${CMAKE_SOURCE_DIR}/src/platform/windows"
  )
  target_link_libraries(suborno_tsf_input_smoke PRIVATE
    suborno_tsf_support user32 gdi32 ole32 shell32 advapi32
  )
  suborno_configure_cpp_target(suborno_tsf_input_smoke)

  add_executable(suborno_tsf_profile_activate
    windows/windows_tsf_profile_activate.cpp
    "${CMAKE_SOURCE_DIR}/src/platform/windows/tsf/Globals.cpp"
  )
  target_include_directories(suborno_tsf_profile_activate PRIVATE
    "${CMAKE_SOURCE_DIR}/src/platform/windows"
  )
  target_link_libraries(suborno_tsf_profile_activate PRIVATE
    suborno_tsf_support ole32 oleaut32 shell32 advapi32
  )
  suborno_configure_cpp_target(suborno_tsf_profile_activate)

  add_executable(suborno_tsf_dll_lock_holder WIN32 windows/windows_tsf_dll_lock_holder.cpp)
  target_link_libraries(suborno_tsf_dll_lock_holder PRIVATE user32 shell32)
  set_target_properties(suborno_tsf_dll_lock_holder PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests"
  )
  suborno_configure_cpp_target(suborno_tsf_dll_lock_holder)
endif()
