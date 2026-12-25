# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
include_guard(GLOBAL)

option(SUBORNO_ENABLE_SANITIZERS "Enable address and undefined sanitizers" OFF)

# Keep in sync with suborno_enable_sanitizers in cmake/ProjectOptions.cmake
# (the definition the top-level build actually uses): instrument the target
# being compiled -- including the engine library, not only tests -- abort on
# the first UBSan finding instead of recovering, and propagate the sanitizer
# runtime link requirement from static libraries to their consumers.
function(suborno_enable_sanitizers target_name)
  if(SUBORNO_ENABLE_SANITIZERS AND NOT MSVC)
    get_target_property(target_type ${target_name} TYPE)
    target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined
                                                  -fno-sanitize-recover=all -fno-omit-frame-pointer)
    if(target_type STREQUAL "STATIC_LIBRARY")
      target_link_options(${target_name} INTERFACE -fsanitize=address,undefined)
    else()
      target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
endfunction()
