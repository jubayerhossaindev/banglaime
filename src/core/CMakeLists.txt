# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
add_library(
  suborno_engine STATIC
  unicode/Unicode.cpp
  unicode/Normalization.cpp
  common/MappedFile.cpp
  phonetic/Dictionary.cpp
  phonetic/BornoPhonetic.cpp
  phonetic/AvroPhonetic.cpp
  phonetic/KhiproEngine.cpp
  phonetic/ImeEngine.cpp
  phonetic/SuggestionEngine.cpp
  phonetic/WfstModel.cpp
  layouts/FixedLayouts.cpp
  composition/CompositionEngine.cpp)

target_include_directories(
  suborno_engine
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/common"
         "${CMAKE_CURRENT_SOURCE_DIR}/phonetic" "${CMAKE_CURRENT_SOURCE_DIR}/unicode"
         "${CMAKE_CURRENT_SOURCE_DIR}/layouts" "${CMAKE_CURRENT_SOURCE_DIR}/composition")

target_compile_features(suborno_engine PUBLIC cxx_std_23)

if(MSVC)
  target_compile_options(suborno_engine PRIVATE /W4 /WX /utf-8 /permissive-)
  target_compile_definitions(suborno_engine PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(suborno_engine PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# SUBORNO_ENABLE_SANITIZERS and SUBORNO_ENABLE_COVERAGE instrument the
# engine itself, not only the tests that link it; consumers inherit the
# sanitizer/coverage runtime link requirement through this target's
# INTERFACE link options.
suborno_enable_sanitizers(suborno_engine)
suborno_enable_coverage(suborno_engine)
