# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for DONTCARE activation deferral (slice AB):
#   Microsoft documents TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE as: when
#   the current input language does not match the profile language,
#   TSF only marks the profile to be activated when that language is
#   later switched; with the flag off, a mismatch fails the call.
#   It is therefore deferred activation, never immediate activation.
#
#   The cf3c27b experiment added the flag in the unified
#   ActivateSubornoProfileAndVerify whenever the HOST thread's
#   GetKeyboardLayout(0) LANGID differed from 0x0845 -- decided before
#   ChangeCurrentLanguage(0x0845) ran on that same host thread, and
#   without ever reading the target (Explorer/VS Code/...) thread.
#   So flag presence was arbitrary w.r.t. the target: host-English
#   added a deferral mark to every path (explicit Top Bar select,
#   foreground watcher, Explorer/Search focus reactivation, install
#   moment, whole-desktop recovery), while host-Bangla omitted it
#   even when the target thread was still English. A deferred mark
#   also outlives the call: a later language switch can activate
#   Suborno after the user deliberately chose English, while
#   GetActiveProfile verification already reported the deferred
#   attempt as failure -- the mark buys no success, only side effects.
#
#   Trusted sequence (Mozc-style, and this file's own header comment):
#   ChangeCurrentLanguage(0x0845) on the calling thread, then
#   ActivateProfile with TF_IPPMF_FORPROCESS|TF_IPPMF_FORSESSION
#   only, then GetActiveProfile verification. Explorer rename/search
#   keeps its EVENT_OBJECT_FOCUS reactivation (WinEvent, out of
#   context, Explorer/SearchApp only); removing DONTCARE must not
#   remove that focus path.
#
# Source contract, not runtime proof: target-PID ActivateEx + exact
# Unicode readback in Explorer rename/search, VS Code first key and
# the one-select session leg (CI/PC) are the runtime proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/Globals.cpp" globals_text)
file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "DONTCARE contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "DONTCARE contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1: the deferral flag is never OR-ed into activation flags, on any
# path. (The explanatory header comment may still name it.)
require_absent("${globals_text}" "flags |= TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE"
               "explicit/watcher/focus activation must not defer with DONTCARE")
require_absent("${globals_text}" "FORPROCESS|FORSESSION|DONTCARE (experiment)"
               "the cf3c27b DONTCARE experiment must stay reverted")

# 2: base flags are exactly the Mozc-style session activation.
require_contains(
  "${globals_text}" "constexpr DWORD kActivateFlags = TF_IPPMF_FORPROCESS | TF_IPPMF_FORSESSION;"
  "activation flags must be FORPROCESS|FORSESSION only")
require_contains("${globals_text}" "const DWORD flags = kActivateFlags;"
                 "ActivateSubornoProfileAndVerify must use the base flags unchanged")

# 3: language switch precedes ActivateProfile inside each attempt, so
# a mismatch fails visibly instead of being marked for later.
string(FIND "${globals_text}" "ChangeCurrentLanguageToSubornoImpl();" lang_at)
string(FIND "${globals_text}" "manager->ActivateProfile(" activate_at)
if(lang_at EQUAL -1
   OR activate_at EQUAL -1
   OR NOT lang_at LESS activate_at)
  message(
    FATAL_ERROR "DONTCARE contract broken: ChangeCurrentLanguage must run before ActivateProfile")
endif()

# 4: Explorer/Search focus reactivation survives the DONTCARE removal:
# out-of-context WinEvent focus hook, gated to explorer/SearchApp.
require_contains("${main_text}" "EVENT_OBJECT_FOCUS"
                 "Explorer rename/search focus reactivation must remain")
require_contains("${main_text}" "base == L\"explorer.exe\" || base == L\"SearchApp.exe\""
                 "focus reactivation must stay gated to Explorer/SearchApp")
require_contains("${main_text}" "WINEVENT_OUTOFCONTEXT"
                 "focus/foreground watching must stay out-of-context (no keyboard hook)")

message(STATUS "DONTCARE activation contract holds")
