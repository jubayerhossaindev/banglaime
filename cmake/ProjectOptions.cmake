# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
option(SUBORNO_ENABLE_SANITIZERS
       "Enable AddressSanitizer and UndefinedBehaviorSanitizer for supported targets" OFF)
option(SUBORNO_ENABLE_COVERAGE
       "Enable gcov-compatible coverage instrumentation for supported targets" OFF)
option(SUBORNO_BUILD_FUZZERS "Build Clang libFuzzer smoke target for portable engine input paths"
       OFF)

if((SUBORNO_ENABLE_SANITIZERS OR SUBORNO_ENABLE_COVERAGE) AND NOT CMAKE_CXX_COMPILER_ID MATCHES
                                                              "GNU|Clang")
  message(FATAL_ERROR "Sanitizers and coverage instrumentation require GCC or Clang.")
endif()

if(SUBORNO_BUILD_FUZZERS AND (NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR WIN32))
  message(FATAL_ERROR "SUBORNO_BUILD_FUZZERS requires the Clang compiler on a non-Windows host.")
endif()

if(SUBORNO_BUILD_FUZZERS AND NOT BUILD_TESTING)
  message(FATAL_ERROR "SUBORNO_BUILD_FUZZERS requires BUILD_TESTING=ON.")
endif()

# Compiles the target as C++23 (PRIVATE: consumers state their own
# requirement) with the project warning set treated as errors:
# /W4 /WX /utf-8 /permissive- on MSVC, -Wall -Wextra -Wpedantic -Werror
# elsewhere. This is the definition the top-level build uses.
function(suborno_configure_cpp_target target_name)
  target_compile_features(${target_name} PRIVATE cxx_std_23)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /WX /utf-8 /permissive-)
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
endfunction()

# Instruments one target with AddressSanitizer + UndefinedBehaviorSanitizer.
# This must be applied to the engine library itself, not only to the test
# executable: sanitizer checks are emitted where the code is compiled, so a
# test binary linked against an uninstrumented static engine would never
# report a memory error or UB inside engine code.
#
# -fno-sanitize-recover=all makes the first UBSan finding abort with a
# nonzero exit instead of printing a diagnostic and continuing (UBSan's
# recoverable default), which would otherwise let CI stay green despite UB.
# ASan already aborts on its first finding; the flag covers the UBSan half.
# It is a code-generation flag, so it belongs on the compile line of every
# instrumented target, not on link lines.
function(suborno_enable_sanitizers target_name)
  if(SUBORNO_ENABLE_SANITIZERS)
    get_target_property(target_type ${target_name} TYPE)
    target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined
                                                  -fno-sanitize-recover=all -fno-omit-frame-pointer)
    if(target_type STREQUAL "STATIC_LIBRARY")
      # A static library has no link step of its own, so the sanitizer
      # runtime requirement travels with it: every executable or shared
      # library that links this target also links the ASan/UBSan runtime
      # its instrumented objects reference (__asan_*/__ubsan_* symbols).
      target_link_options(${target_name} INTERFACE -fsanitize=address,undefined)
    else()
      target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
endfunction()

# When SUBORNO_ENABLE_COVERAGE is on, instruments one target for gcov
# coverage (--coverage at -O0 with debug info). This must be applied to
# the engine library itself, not only to the test executable: coverage
# counters are emitted where the code is compiled, so a test binary
# linked against an uninstrumented static engine produces no .gcno/.gcda
# for engine sources and gcovr reports no engine lines at all.
function(suborno_enable_coverage target_name)
  if(SUBORNO_ENABLE_COVERAGE)
    get_target_property(target_type ${target_name} TYPE)
    target_compile_options(${target_name} PRIVATE --coverage -O0 -g)
    if(target_type STREQUAL "STATIC_LIBRARY")
      # A static library has no link step of its own, so the coverage
      # runtime requirement travels with it: every executable or shared
      # library that links this target also links the gcov runtime its
      # instrumented objects reference (__gcov_* symbols), including
      # consumers that are not themselves instrumented.
      target_link_options(${target_name} INTERFACE --coverage)
    else()
      target_link_options(${target_name} PRIVATE --coverage)
    endif()
  endif()
endfunction()
