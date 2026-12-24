# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)

cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(cmake/Version.cmake)
project(
  SubornoIME
  VERSION ${SUBORNO_PROJECT_VERSION}
  LANGUAGES CXX)

include(CTest)
include(cmake/ProjectOptions.cmake)
include(cmake/InstallRules.cmake)

option(SUBORNO_BUILD_BENCHMARKS "Build dependency-free engine microbenchmarks" OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(src)
add_subdirectory(tools)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

if(SUBORNO_BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()

if(WIN32)
  add_subdirectory(apps/desktop)
endif()
add_subdirectory(apps/diagnostics)
