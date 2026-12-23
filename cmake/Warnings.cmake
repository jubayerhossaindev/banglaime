# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
include_guard(GLOBAL)

# Compiles the target with the project warning set, without promoting
# warnings to errors (unlike suborno_configure_cpp_target): /W4 on MSVC,
# -Wall -Wextra -Wpedantic elsewhere.
function(suborno_enable_warnings target_name)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()
