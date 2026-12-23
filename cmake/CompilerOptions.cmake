# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
include_guard(GLOBAL)

# Requires C++23 from the target and its consumers (PUBLIC), with
# compiler-specific language extensions turned off.
function(suborno_set_cpp23 target_name)
  target_compile_features(${target_name} PUBLIC cxx_std_23)
  set_target_properties(${target_name} PROPERTIES CXX_EXTENSIONS OFF)
endfunction()

# Requires C++23 (PUBLIC) and compiles the target itself with the
# project warning set treated as errors: /W4 /WX on MSVC,
# -Wall -Wextra -Wpedantic -Werror elsewhere.
function(suborno_configure_cpp_target target_name)
  target_compile_features(${target_name} PUBLIC cxx_std_23)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /WX /utf-8 /permissive-)
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
endfunction()
