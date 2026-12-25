# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract: CI run 51795685246 candidate probe found the
# popup and its numbered title, but UIA exposed 0 ListItem children.
# The MSAA simple-children provider alone did not bridge to UIA
# ListItem/SelectionItem on the runner, so the candidate window must
# answer UiaRootObjectId with the shared native UIA provider (the
# same one the desktop windows use), exposing each entry as a
# selectable ListItem. MSAA (OBJID_CLIENT) stays as the fallback.
# Runtime proof is scripts/windows/candidate_window_probe.ps1 in CI.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/display/CandidateWindow.cpp" candidate_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/CMakeLists.txt" tsf_cmake_text)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "Candidate UIA contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

require_contains("${candidate_text}" "HandleAccessibilityGetObject"
                 "candidate must answer UiaRootObjectId with the native UIA provider")
require_contains("${candidate_text}" "UIA_ListItemControlTypeId"
                 "candidate entries must be UIA ListItems")
require_contains("${candidate_text}" ".selectable = true"
                 "candidate entries must expose SelectionItem")
require_contains("${candidate_text}" "LresultFromObject(IID_IAccessible"
                 "MSAA fallback for OBJID_CLIENT must stay")
require_contains("${tsf_cmake_text}" "AccessibilityProvider.cpp"
                 "TSF DLL must compile the shared UIA provider")
require_contains("${tsf_cmake_text}" "uiautomationcore"
                 "TSF DLL must link UIAutomationCore")

message(STATUS "Candidate UIA contract holds")
