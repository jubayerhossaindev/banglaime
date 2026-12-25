# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
include_guard(GLOBAL)

# Warns (does not fail) when a target that is meant to stay portable
# lists a source whose path mentions a platform layer, so a Windows-only
# file cannot slip into the portable engine unnoticed.
function(suborno_check_portable_target target_name)
  get_target_property(target_sources ${target_name} SOURCES)
  foreach(source_file IN LISTS target_sources)
    if(source_file MATCHES "platform|windows|win32")
      message(WARNING "Target ${target_name} includes a platform-specific source: ${source_file}")
    endif()
  endforeach()
endfunction()
