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
#   only, then GetActiveProfile verification.
#
#   Evidence update (CI run 51669814142, missing-en-us installer leg):
#   removing DONTCARE entirely broke install provision --
#   ChangeCurrentLanguage(0x0845) returned E_FAIL (current language
#   stayed 0x0809) and ActivateProfile without DONTCARE then also
#   returned E_FAIL, exactly the documented mismatch failure. The
#   pre-removal build 43caeae passed this leg. DONTCARE therefore
#   returns only as attempt 2, after the immediate attempt has
#   demonstrably failed, on explicit-Bangla paths only; it is never
#   added up front from the host LANGID alone, and GetActiveProfile
#   verification still decides. Explorer rename/search keeps its
#   EVENT_OBJECT_FOCUS reactivation (WinEvent, out of context,
#   Explorer/SearchApp only).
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

# 1: green-baseline activation only (23fe74a). DONTCARE/ENABLEPROFILE/
# ActivateLanguageProfile fallbacks were falsified against the
# provision-thread E_FAIL (CI 51670264657/51670707871/51671120750);
# the actual break was the installer gating Setup success on the
# provision exit code, which the green [Run] entry ignored.
# ProvisionSubornoForInstall gates on enable+verified default and
# records the deferred session activation instead of hiding it.
require_contains("${globals_text}" "attemptActivation(1)"
                 "immediate attempt must run first")
require_contains("${globals_text}" "attemptActivation(2)"
                 "identical retry must remain")
require_contains("${globals_text}" "ProvisionSubornoForInstall"
                 "install provision must gate on enable+default")
require_contains("${globals_text}" "ProvisionActivationHr"
                 "deferred session activation must be recorded")
require_absent("${globals_text}" "ActivateLanguageProfile(SubornoTSFCLSID"
               "ActivateLanguageProfile fallback must stay removed (falsified)")
require_absent("${globals_text}" "FORPROCESS|FORSESSION|DONTCARE (experiment)"
               "the cf3c27b DONTCARE experiment must stay reverted")

# 2: base flags are exactly the Mozc-style session activation.
require_contains(
  "${globals_text}" "constexpr DWORD kActivateFlags = TF_IPPMF_FORPROCESS | TF_IPPMF_FORSESSION;"
  "activation flags must be FORPROCESS|FORSESSION only")
require_contains("${globals_text}" "kActivateFlags);"
                 "ActivateSubornoProfileAndVerify must use the base flags")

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

# 4: Explorer/Search focus reactivation survives:
# out-of-context WinEvent focus hook, gated to explorer/SearchApp.
require_contains("${main_text}" "EVENT_OBJECT_FOCUS"
                 "Explorer rename/search focus reactivation must remain")
require_contains("${main_text}" "base == L\"explorer.exe\" || base == L\"SearchApp.exe\""
                 "focus reactivation must stay gated to Explorer/SearchApp")
require_contains("${main_text}" "WINEVENT_OUTOFCONTEXT"
                 "focus/foreground watching must stay out-of-context (no keyboard hook)")

message(STATUS "DONTCARE activation contract holds")
