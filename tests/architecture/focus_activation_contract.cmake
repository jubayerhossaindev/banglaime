# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for Explorer/Search focus reactivation cost
# (slice AD) and the removal of the Bangla-observed HKL discriminator:
#
#   1. Focus debounce. EVENT_OBJECT_FOCUS fires for every Explorer /
#      SearchApp focus change (rename edit, search box, address bar,
#      file list, navigation pane). The focus dispatch used to call
#      OnForegroundChanged(target, /*isRetry=*/true), and the retry
#      flag bypassed the same-window foreground debounce entirely, so
#      every focus change ran a full hidden FORSESSION activation
#      (ActivateSubornoForForegroundApp) on the host UI thread. On the
#      4 GB target PC a focus burst meant a burst of cross-process
#      COM activations. Contract: activation reasons are explicit;
#      only the Focus reason is debounced, leading-edge first (the
#      rename edit's first focus activates immediately, so the first
#      keystroke is not delayed) with a trailing-edge timer that
#      coalesces a burst into one final activation for the latest
#      target, so the last focus of a burst is never dropped either.
#      Explicit Top Bar select / toggle-on never enter this path and
#      foreground / retry / settings-notify reactivation must not be
#      caught by the focus debounce. Mode-off/English still returns
#      before any activation, including the trailing call, which
#      re-enters the full mode check.
#
#   2. No HKL discriminator, on any path. The Bangla-observed window
#      map and its deliberate-English persist (foreground + focus +
#      timer) are removed: HKL reports 0x0409 even while Bangla typing
#      works, so "was Bangla HKL, now non-Bangla HKL" was never proof
#      of a deliberate switch, and a recycled HWND could inherit the
#      stale verdict. Deliberate English is learned from the profile
#      sink / langprofile deactivation / pending choice only; HKL
#      survives as the targetLangId watcher-log field.
#
# Source contract, not runtime proof: Explorer rename/search exact
# Unicode readback, focus-burst watcher-log activation counts and
# deliberate-English behaviour in Explorer (CI/PC) are the proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "focus activation contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "focus activation contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1a: explicit activation reasons; focus is its own reason, not a
# retry flag that bypasses every debounce.
require_contains("${main_text}" "enum class ActivationReason" "activation reasons must be explicit")
require_contains("${main_text}" "OnForegroundChanged(target, ActivationReason::Focus)"
                 "Explorer/Search focus dispatch must use the Focus reason")
require_absent("${main_text}" "OnForegroundChanged(target, true)"
               "focus dispatch must not reuse the retry flag")

# 1b: focus debounce window is 300-500 ms, gated to the Focus reason
# only, so explicit/foreground/retry activation is never delayed.
require_contains("${main_text}" "constexpr ULONGLONG kFocusReactivationDebounceMs = 400;"
                 "focus debounce must be a bounded 300-500 ms window")
require_contains(
  "${main_text}"
  "reason == ActivationReason::Focus &&\n        now - lastFocusActivationTick_ < kFocusReactivationDebounceMs"
  "only Focus activations may be focus-debounced")
require_contains(
  "${main_text}" "reason == ActivationReason::Foreground && foreground == lastForeground_"
  "the same-window debounce must stay foreground-only")

# 1c: trailing edge: a debounced burst arms one timer for the latest
# target and the timer re-enters with FocusTrailing only while that
# window is still foreground, so neither the first (leading edge) nor
# the last focus of a burst is dropped.
require_contains("${main_text}" "pendingFocusForeground_ = foreground;"
                 "debounced focus must remember the latest target")
require_contains("${main_text}" "kFocusDebounceTimerId"
                 "trailing-edge focus activation needs its own timer")
require_contains("${main_text}" "OnForegroundChanged(focusTarget, ActivationReason::FocusTrailing)"
                 "trailing timer must re-enter as FocusTrailing")
require_contains("${main_text}" "focusTarget == GetForegroundWindow()"
                 "trailing activation must not fire for a window left behind")

# 1d: mode-off/English returns before activation on every reason,
# including the trailing focus call.
string(FIND "${main_text}" "TraceWatcher(L\"mode-off\"" mode_off_at)
string(FIND "${main_text}" "ActivateSubornoForForegroundApp(settings_.imeEnabled)" activation_at)
if(mode_off_at EQUAL -1
   OR activation_at EQUAL -1
   OR NOT mode_off_at LESS activation_at)
  message(FATAL_ERROR "focus activation contract broken: mode-off must return before activation")
endif()

# 2: no observed-window map and no HKL English persist returns, on the
# focus path or anywhere else; HKL stays a log field only.
require_absent("${main_text}" "banglaObservedWindows_"
               "Bangla-observed window map must not return")
require_absent("${main_text}" "WasBanglaObservedWindow"
               "HKL discriminator lookup must not return")
require_absent("${main_text}" "RememberBanglaObservedWindow"
               "HKL observation recording must not return")
require_absent("${main_text}" "deliberate-english\""
               "HKL deliberate-English persist must not return")
require_contains("${main_text}" "targetLangId=0x%04X"
                 "HKL/langid must stay available as a watcher-log field")

message(STATUS "focus activation contract holds")
