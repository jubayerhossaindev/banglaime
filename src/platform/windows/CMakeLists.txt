# Copyright (C) 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Entry point for the Windows platform layer. The text service itself is
# defined one level down; this file only adds the standalone helper the
# installer runs when a locked TSF DLL has to be released through the
# Restart Manager before it can be replaced or removed.

add_subdirectory(tsf)

if(WIN32)
  add_executable(SubornoTsfCleanup "${CMAKE_SOURCE_DIR}/src/installer/SubornoTsfCleanup.cpp")
  # Restart Manager for the lock release, user32 for its window calls.
  target_link_libraries(SubornoTsfCleanup PRIVATE rstrtmgr user32)
  # Unicode throughout, no min/max macros, Windows 10 API surface.
  target_compile_definitions(SubornoTsfCleanup PRIVATE UNICODE _UNICODE NOMINMAX
                                                       _WIN32_WINNT=0x0A00)
  # Land next to the other binaries so packaging picks it up from the
  # build root.
  set_target_properties(SubornoTsfCleanup PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  suborno_configure_cpp_target(SubornoTsfCleanup)
endif()
