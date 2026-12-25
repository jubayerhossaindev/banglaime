# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
project(SubornoPortableLayoutTests LANGUAGES CXX)

include(CTest)

add_executable(khipro_port_tests khipro_port_tests.cpp)
target_compile_features(khipro_port_tests PRIVATE cxx_std_23)
target_link_libraries(khipro_port_tests PRIVATE suborno_engine)
target_include_directories(khipro_port_tests
                           PRIVATE "${CMAKE_SOURCE_DIR}/resources/layouts/phonetic")

# BUG-033: phonetic_layout_tests links the production engine only; the
# former header-only copies under resources/layouts/phonetic/ are gone
# (Borno reference header now lives in tests/upstream_reference/).
add_executable(phonetic_layout_tests phonetic_layout_tests.cpp)
target_compile_features(phonetic_layout_tests PRIVATE cxx_std_23)
target_link_libraries(phonetic_layout_tests PRIVATE suborno_engine)

foreach(test_target IN ITEMS khipro_port_tests phonetic_layout_tests)
  if(MSVC)
    target_compile_options(${test_target} PRIVATE /W4 /WX /utf-8)
  else()
    target_compile_options(${test_target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
  # Same sanitizer instrumentation as the main test binary and the engine
  # they link; without it these tests ran uninstrumented even with
  # SUBORNO_ENABLE_SANITIZERS=ON.
  suborno_enable_sanitizers(${test_target})
endforeach()

add_test(NAME khipro_port_regression
         COMMAND khipro_port_tests "${CMAKE_SOURCE_DIR}/resources/layouts/phonetic/bn-khipro.mim")
add_test(NAME phonetic_layout_regression COMMAND phonetic_layout_tests)
