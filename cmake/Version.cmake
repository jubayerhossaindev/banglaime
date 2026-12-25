# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
include_guard(GLOBAL)

# Single source: src/core/common/SubornoVersion.h (owner decision
# 2026-12-26, product version 0.1.0). Parse it here so CMake, the
# version resources and the release workflow can never drift.
file(READ "${CMAKE_CURRENT_LIST_DIR}/../src/core/common/SubornoVersion.h"
     _suborno_version_header)
foreach(_pair "MAJOR Major" "MINOR Minor" "PATCH Patch")
  string(REPLACE " " ";" _pair_list "${_pair}")
  list(GET _pair_list 0 _part)
  list(GET _pair_list 1 _part_name)
  string(REGEX MATCH "k${_part_name} = ([0-9]+)" _match
               "${_suborno_version_header}")
  if(CMAKE_MATCH_1 STREQUAL "")
    message(FATAL_ERROR "version k${_part_name} missing in SubornoVersion.h")
  endif()
  set(SUBORNO_VERSION_${_part} "${CMAKE_MATCH_1}")
endforeach()
set(SUBORNO_PROJECT_VERSION
    "${SUBORNO_VERSION_MAJOR}.${SUBORNO_VERSION_MINOR}.${SUBORNO_VERSION_PATCH}")
set(SUBORNO_VERSION_FILE "${SUBORNO_PROJECT_VERSION}.0")
set(SUBORNO_VERSION_COMMA
    "${SUBORNO_VERSION_MAJOR},${SUBORNO_VERSION_MINOR},${SUBORNO_VERSION_PATCH},0")
