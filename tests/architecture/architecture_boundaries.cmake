# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
if(NOT DEFINED ENGINE_ROOT)
  set(ENGINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../src/core")
endif()

file(GLOB_RECURSE ENGINE_SOURCES "${ENGINE_ROOT}/*.cpp" "${ENGINE_ROOT}/*.h")

foreach(source_file IN LISTS ENGINE_SOURCES)
  file(READ "${source_file}" source_text)
  if(source_text MATCHES "(<Windows\\.h>|<win[a-zA-Z]*\\.h>|#include[ \t]+[<\\\"]windows/)")
    message(FATAL_ERROR "Platform dependency found in portable core: ${source_file}")
  endif()
endforeach()
