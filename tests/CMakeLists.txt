# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
file(
  WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_framework.h"
  [=[
#ifndef SUBORNO_TESTS_TEST_FRAMEWORK_H
#define SUBORNO_TESTS_TEST_FRAMEWORK_H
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
inline std::string AssetPath(const std::string& relative) {
#ifdef SUBORNO_ASSETS_DIR
  return std::string(SUBORNO_ASSETS_DIR) + "/" + relative;
#else
  return "resources/" + relative;
#endif
}
}
// EXPECT_* are real template functions, not macros, so the generated
// header needs no cppcoreguidelines-macro-usage allowance. They stay at
// global scope to keep existing unqualified call sites working, and
// EXPECT_TRUE/EXPECT_FALSE take the condition by const reference and
// static_cast it to bool so explicit operator bool (e.g. ComPtr) keeps
// working exactly as it did through the old macros.
template <typename Actual, typename Expected>
void EXPECT_EQ(const Actual& actual, const Expected& expected) {
  ::suborno::test::ExpectEq(actual, expected);
}
template <typename Condition>
void EXPECT_TRUE(const Condition& condition) {
  ::suborno::test::ExpectTrue(static_cast<bool>(condition), "EXPECT_TRUE failed");
}
template <typename Condition>
void EXPECT_FALSE(const Condition& condition) {
  ::suborno::test::ExpectTrue(!static_cast<bool>(condition), "EXPECT_FALSE failed");
}
#endif // SUBORNO_TESTS_TEST_FRAMEWORK_H
]=])

file(
  WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_main.cpp"
  [=[
#include "test_framework.h"

#include <exception>
#include <iostream>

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

add_executable(
  suborno_tests
  "${CMAKE_CURRENT_BINARY_DIR}/test_main.cpp"
  unit/phonetic/test_avro_phonetic.cpp
  unit/phonetic/test_avro_golden.cpp
  unit/phonetic/test_avro_upstream_differential.cpp
  unit/phonetic/test_borno_phonetic.cpp
  unit/phonetic/test_borno_golden.cpp
  unit/phonetic/test_borno_upstream_differential.cpp
  unit/phonetic/test_khipro.cpp
  unit/phonetic/test_khipro_golden.cpp
  unit/phonetic/test_khipro_golden_keyspace.cpp
  unit/phonetic/test_autocorrect_stub.cpp
  unit/phonetic/test_dictionary_pack.cpp
  unit/unicode/test_unicode.cpp
  unit/layouts/test_fixed_layouts.cpp
  unit/layouts/test_fixed_layouts_golden.cpp
  unit/layouts/test_fixed_layouts_upstream_differential.cpp
  unit/composition/test_composition.cpp
  unit/settings/test_settings_transaction.cpp
  unit/settings/test_settings_persistence.cpp
  unit/settings/test_settings_store.cpp
  unit/layouts/test_layout_editor_rules.cpp
  unit/layouts/test_us_qwerty_key.cpp
  unit/theme/test_theme_contrast.cpp
  unit/candidate/test_candidate_animation.cpp
  unit/update/test_update_info.cpp
  unit/installer/test_payload_archive.cpp
  unit/installer/test_version_policy.cpp
  "${CMAKE_SOURCE_DIR}/apps/installer/PayloadArchive.cpp"
  unit/com/test_com_ptr.cpp
  unit/com/test_com_boundary.cpp
  unit/phonetic/test_suggestion_engine.cpp
  integration/test_ime_engine.cpp
  integration/test_golden_corpus.cpp)

target_link_libraries(suborno_tests PRIVATE suborno_engine)
target_include_directories(
  suborno_tests
  PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
          "${CMAKE_CURRENT_SOURCE_DIR}"
          # Suborno's own test support headers (e.g. the autocorrect stub the
          # remaining reference headers include by bare file name).
          "${CMAKE_CURRENT_SOURCE_DIR}/support"
          "${CMAKE_SOURCE_DIR}/src/platform/windows"
          "${CMAKE_SOURCE_DIR}/apps/installer")
# Reference-oracle headers (tests/upstream_reference/) are pinned upstream
# copies, not Suborno code: expose them as SYSTEM includes so clang-tidy
# (SystemHeaders off) and compiler warnings skip them, matching the
# clang-format exclusion in static-analysis.yml. Differential tests include
# them by bare file name.
target_include_directories(suborno_tests SYSTEM
                           PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/upstream_reference")
target_compile_definitions(suborno_tests PRIVATE SUBORNO_ASSETS_DIR="${CMAKE_SOURCE_DIR}/resources"
                                                 SUBORNO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
suborno_configure_cpp_target(suborno_tests)
suborno_enable_sanitizers(suborno_tests)
suborno_enable_coverage(suborno_tests)
if(SUBORNO_ENABLE_SANITIZERS)
  # Lets the perf tests relax their wall-clock threshold: sanitizer
  # instrumentation inflates per-call latency by an order of magnitude,
  # so the normal-build budget would fail on overhead, not on a
  # regression. The measurement itself still runs and is printed.
  target_compile_definitions(suborno_tests PRIVATE SUBORNO_SANITIZERS_ENABLED=1)
endif()
add_test(NAME SubornoUnitAndRegression COMMAND suborno_tests)

# Held-out suggestion evaluation harness (manual; not a CTest gate).
add_executable(suborno_suggestion_eval eval/eval_suggestion.cpp)
add_executable(suborno_pack_lexicon eval/pack_lexicon.cpp)
add_executable(suborno_bench_autocorrect_dictionary eval/bench_autocorrect_dictionary.cpp)
target_link_libraries(suborno_bench_autocorrect_dictionary PRIVATE suborno_engine)
suborno_configure_cpp_target(suborno_bench_autocorrect_dictionary)
suborno_enable_sanitizers(suborno_bench_autocorrect_dictionary)
target_link_libraries(suborno_pack_lexicon PRIVATE suborno_engine)
suborno_configure_cpp_target(suborno_pack_lexicon)
suborno_enable_sanitizers(suborno_pack_lexicon)
target_link_libraries(suborno_suggestion_eval PRIVATE suborno_engine)
suborno_configure_cpp_target(suborno_suggestion_eval)
suborno_enable_sanitizers(suborno_suggestion_eval)

add_subdirectory(portable-layout)

add_test(NAME engine_platform_independence
         COMMAND "${CMAKE_COMMAND}" "-DENGINE_ROOT=${CMAKE_SOURCE_DIR}/src/core" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/architecture_boundaries.cmake")

add_test(NAME topbar_paint_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/topbar_paint_contract.cmake")

add_test(NAME pending_english_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/pending_english_contract.cmake")

add_test(NAME startas_sink_guard_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/startas_sink_guard_contract.cmake")

add_test(NAME mouse_switcher_english_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/mouse_switcher_english_contract.cmake")

add_test(NAME composition_context_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/composition_context_contract.cmake")

add_test(NAME default_override_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/default_override_contract.cmake")

add_test(NAME dontcare_activation_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/dontcare_activation_contract.cmake")

add_test(NAME ready_barrier_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/ready_barrier_contract.cmake")

add_test(NAME focus_activation_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/focus_activation_contract.cmake")

add_test(NAME uninstall_per_user_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/uninstall_per_user_contract.cmake")

add_test(NAME sbd_provision_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/sbd_provision_contract.cmake")

add_test(NAME press_capture_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/press_capture_contract.cmake")

add_test(NAME osk_reference_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/osk_reference_contract.cmake")

add_test(NAME learnt_choices_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/learnt_choices_contract.cmake")

add_test(NAME indicator_ci_proof_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/indicator_ci_proof_contract.cmake")

add_test(NAME installer_upgrade_no_block_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/installer_upgrade_no_block_contract.cmake")

add_test(NAME upgrade_rollback_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/upgrade_rollback_contract.cmake")

add_test(NAME native_installer_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/native_installer_contract.cmake")

add_test(NAME reference_ui_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/reference_ui_contract.cmake")

add_test(NAME custom_native_no_dependency_contract
         COMMAND "${CMAKE_COMMAND}" "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}" -P
                 "${CMAKE_CURRENT_SOURCE_DIR}/architecture/custom_native_no_dependency_contract.cmake")

if(SUBORNO_BUILD_FUZZERS)
  file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/fuzz_corpus/"
       DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/fuzz_corpus")

  # -fno-sanitize-recover=all: a UBSan finding in fuzzed engine code must
  # abort (and be reported as a crash) instead of printing and continuing.
  target_compile_options(suborno_engine PRIVATE -fsanitize=fuzzer-no-link,address,undefined
                                                -fno-sanitize-recover=all -fno-omit-frame-pointer)
  target_link_options(suborno_tests PRIVATE -fsanitize=address,undefined)
  # The engine the perf tests time is ASan/UBSan-instrumented in this
  # configuration too, so relax their latency budget the same way.
  target_compile_definitions(suborno_tests PRIVATE SUBORNO_SANITIZERS_ENABLED=1)

  add_executable(suborno_engine_fuzzer fuzz/fuzz_engine.cpp)
  target_link_libraries(suborno_engine_fuzzer PRIVATE suborno_engine)
  target_compile_options(
    suborno_engine_fuzzer PRIVATE -fsanitize=fuzzer-no-link,address,undefined
                                  -fno-sanitize-recover=all -fno-omit-frame-pointer)
  target_link_options(suborno_engine_fuzzer PRIVATE -fsanitize=fuzzer,address,undefined)
  suborno_configure_cpp_target(suborno_engine_fuzzer)
  add_test(NAME suborno_engine_fuzz_smoke
           COMMAND suborno_engine_fuzzer -runs=64 -max_len=64 -timeout=5 -verbosity=0
                   "${CMAKE_CURRENT_BINARY_DIR}/fuzz_corpus")
  set_tests_properties(suborno_engine_fuzz_smoke PROPERTIES TIMEOUT 45)
endif()

if(WIN32)
  add_executable(suborno_tsf_input_smoke windows/windows_tsf_input_smoke.cpp
                                         "${CMAKE_SOURCE_DIR}/src/platform/windows/tsf/Globals.cpp")
  target_include_directories(suborno_tsf_input_smoke
                             PRIVATE "${CMAKE_SOURCE_DIR}/src/platform/windows")
  target_link_libraries(suborno_tsf_input_smoke PRIVATE suborno_tsf_support user32 gdi32 ole32
                                                        shell32 advapi32)
  suborno_configure_cpp_target(suborno_tsf_input_smoke)

  add_executable(
    suborno_tsf_profile_activate windows/windows_tsf_profile_activate.cpp
                                 "${CMAKE_SOURCE_DIR}/src/platform/windows/tsf/Globals.cpp")
  target_include_directories(suborno_tsf_profile_activate
                             PRIVATE "${CMAKE_SOURCE_DIR}/src/platform/windows")
  target_link_libraries(suborno_tsf_profile_activate PRIVATE suborno_tsf_support ole32 oleaut32
                                                             shell32 advapi32)
  suborno_configure_cpp_target(suborno_tsf_profile_activate)

  add_executable(suborno_tsf_dll_lock_holder WIN32 windows/windows_tsf_dll_lock_holder.cpp)
  target_link_libraries(suborno_tsf_dll_lock_holder PRIVATE user32 shell32)
  # cmake-format: off
  # always_wrap is ignored inside a nested block (cmakelang 0.6.13), so
  # the formatter would align the value in a deep column and cmake-lint
  # would reject that as C0307. Keep this one statement hand-wrapped.
  set_target_properties(suborno_tsf_dll_lock_holder PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  # cmake-format: on
  suborno_configure_cpp_target(suborno_tsf_dll_lock_holder)
endif()
