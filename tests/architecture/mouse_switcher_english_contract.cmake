# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression/probe contract for the mouse language-switcher English
# residual (slice AI), left by slice P's sink guard:
#
#   A deliberate English choice from the mouse switcher has no Win
#   key and no Win+Space gesture tick, and the shell switcher UI --
#   not the app thread -- may own foreground when the English-layout
#   profile-activation sink, the langprofile-deactivated callback,
#   the NULL-identity callback or Deactivate runs. The deliberate-
#   switch guard (own-host excluded; foreground thread, Win held, or
#   recent Win+Space gesture) can therefore reject it, and the
#   Deactivate pending-English path has the same foreground/gesture
#   shape, so neither learns the choice. Alt+Shift keeps the app
#   thread foreground and Win+Space records the gesture tick, so
#   mouse is the only shell-foreground case.
#
#   The host HKL discriminator that used to cover the common mouse
#   path is REMOVED: HKL is falsified as a decision signal (it reports
#   0x0409 even while Bangla typing works, and a recycled HWND could
#   inherit a stale "was Bangla" verdict and flip a fresh app to
#   English). HKL survives only as the targetLangId watcher-log field.
#   A mouse English choice whose DLL sinks are all guard-rejected is
#   therefore currently unlearned; that residual is accepted until the
#   probe evidence below justifies a guard widening, and must not be
#   papered over by resurrecting an HKL decision.
#
#   Why no behaviour fix yet: widening the guard to "shell
#   foreground" is not proven safe. Explorer foreground also means
#   a desktop/taskbar/Start click, the switcher host process/window
#   class differs across Windows versions, and no existing log
#   records foreground identity, thread-focus age, last-input age
#   or pending pid at the decision points -- so a shell-foreground
#   or recent-focus guard cannot yet be distinguished from the
#   guardless persist slice P removed (own-host/background false
#   English). This contract therefore locks the probe that produces
#   that evidence, and locks the guard and the HKL discriminator
#   against being weakened to fake the fix:
#
#   1. Every English-choice decision point traces one
#      SwitchContextProbe line (foreground pid/tid/class/image,
#      thread-focus/kill-focus/gesture ages, last-input age,
#      pending pid/age), diagnostics opt-in only.
#   2. The English-layout sink still persists only through
#      IsDeliberateSwitchContext; no guardless persist returns.
#   3. No HKL decision returns: no Bangla-observed window map, no
#      deliberate-english HKL persist in foreground handler or timer;
#      the pending-choice timer itself stays.
#
# Source contract, not runtime proof and not acceptance: the mouse
# switcher acceptance leg (Bangla in Notepad -> taskbar switcher ->
# English -> exact Roman readback in Notepad and in a fresh app,
# then switcher back to Suborno -> exact Bangla readback, with
# SUBORNO_TSF_DIAGNOSTICS + SUBORNO_WATCHER_LOG captured) on CI/PC
# is the proof (slice AM leg in test_desktop_app_typing.ps1,
# BLOCKED when the hidden-indicator product state exposes no tray
# surface), and its SwitchContextProbe lines decide which
# discriminator, if any, may widen the guard.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)
file(READ "${SOURCE_ROOT}/scripts/windows/test_desktop_app_typing.ps1" e2e_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.h" tsf_header)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "Mouse-switcher contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "Mouse-switcher contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1: probe helper exists, is diagnostics-gated, and records the
# identity fields the discriminator decision needs.
require_contains("${tsf_text}" "void TraceSwitchContextIdentity("
                 "switch-context probe helper must exist")
require_contains("${tsf_text}" "SwitchContextProbe context=%s foregroundPid=%lu"
                 "probe must log foreground pid/tid")
require_contains("${tsf_text}" "foregroundClass=%s foregroundImage=%s"
                 "probe must log foreground window class and image")
require_contains("${tsf_text}" "threadFocusAgeMs=%lld threadKillFocusAgeMs=%lld"
                 "probe must log thread-focus ages")
require_contains("${tsf_text}" "lastInputAgeMs=%lld pendingPid=%lu pendingAgeMs=%lld"
                 "probe must log last-input age and pending choice")
require_contains("${tsf_header}" "ULONGLONG lastThreadFocusTick_ = 0;"
                 "thread-focus tick member must exist")
require_contains("${tsf_header}" "ULONGLONG lastThreadKillFocusTick_ = 0;"
                 "thread kill-focus tick member must exist")
require_contains("${tsf_text}" "lastThreadFocusTick_ = GetTickCount64();"
                 "OnSetThreadFocus must record the focus tick")
require_contains("${tsf_text}" "lastThreadKillFocusTick_ = GetTickCount64();"
                 "OnKillThreadFocus must record the kill-focus tick")

# 1: every English-choice decision point is probed.
foreach(context "Deactivate" "OnActivated-null-identity" "OnActivated-langprofile-deactivated"
                "ProfileActivationSink-english-layout")
  require_contains("${tsf_text}" "TraceSwitchContextIdentity(\"${context}\""
                   "decision point ${context} must be probed")
endforeach()

# 2: guard not weakened; no guardless English persist returns.
require_contains("${tsf_text}" "bool IsDeliberateSwitchContext(ULONGLONG winSpaceGestureTick)"
                 "deliberate-switch guard must stay")
require_contains("${tsf_text}" "ignored (own-host/background)"
                 "guarded-out English-layout sink must stay traced, not persisted")
require_absent("${tsf_text}" "Guardless:" "no sink may persist a mode choice guardlessly")

# 3: HKL is log-only. No discriminator decision, no observed-window
# state; the langid is still recorded in every watcher log line.
require_absent("${main_text}" "WasBanglaObservedWindow"
               "Bangla-observed HKL discriminator must not return")
require_absent("${main_text}" "banglaObservedWindows_"
               "Bangla-observed window map must not return")
require_absent("${main_text}" "deliberate-english\""
               "foreground HKL English persist must not return")
require_absent("${main_text}" "deliberate-english-timer"
               "timer HKL English persist must not return")
require_contains("${main_text}" "targetLangId=0x%04X"
                 "HKL/langid must stay available as a watcher-log field")
require_contains("${main_text}" "CheckDeliberateEnglishChoice"
                 "pending-choice timer must stay")

# 4: the CI/PC probe legs (slice AM) stay wired into the real-host
# session leg and cannot degrade into a fake PASS: absent tray
# surface / unidentifiable flyout / disabled Alt+Shift hotkey /
# missing log evidence report BLOCKED, the indicator is never
# unhidden to create a surface, and PASS requires exact readbacks
# in the same and a fresh app plus captured probe/watcher lines.
foreach(
  needle
  "function Test-MouseSwitcherEnglishChoice"
  "function Test-AltShiftEnglishChoice"
  "function Find-TrayInputIndicator"
  "Shell_TrayWnd"
  "SwitchContextProbe"
  "SUBORNO_TSF_DIAGNOSTICS"
  "SUBORNO_WATCHER_LOG"
  "[BLOCKED] Mouse switcher English choice"
  "[BLOCKED] Alt+Shift English choice"
  "Mouse switcher fresh app English"
  "Mouse switcher negative control"
  "Alt+Shift fresh app English"
  "Mouse switcher English choice:"
  "Alt+Shift English choice:")
  require_contains("${e2e_text}" "${needle}" "switch-probe E2E leg token must stay: ${needle}")
endforeach()
require_absent("${e2e_text}" "ShowStatus -Value 0"
               "E2E must never unhide the indicator to fake a mouse surface")
require_absent("${e2e_text}" "ShowStatus -Value 4"
               "E2E must never dock the language bar to fake a mouse surface")

message(STATUS "Mouse-switcher probe contract holds (behaviour fix still evidence-gated)")
