# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the target-thread ready barrier and the
# settings-notify delivery gap:
#   1. ActivateEx publishes a ready token (pid+tid+generation) only at
#      the END of a successful activation, after the key sink and the
#      keyboard open/close compartment are live. Host-thread
#      GetActiveProfile success is controller evidence only; this
#      token is the target thread's own "key sink live" proof.
#   2. Deactivate compare-and-swap clears only its own token, so a
#      stale token never claims a deactivated thread is ready and a
#      newer activation's token is never erased by an older instance.
#   3. The host retry chain is a bounded WAIT on that token, not a
#      blind re-activation: it checks the token before arming and
#      before every retry, and stops as soon as the target is ready.
#      The chain stays bounded (kForegroundRetryDelaysMs) and still
#      re-checks persisted mode, so deliberate English is never
#      overridden. No Sleep-based waiting in the host path.
#   4. HWND_BROADCAST never reaches message-only windows (Microsoft:
#      broadcast goes to top-level windows), so the TSF settings
#      watcher (HWND_MESSAGE) was unreachable by NotifySettingsChanged
#      and only the RegNotify thread covered it. Notify must also
#      PostMessage each message-only watcher window found via
#      FindWindowExW(HWND_MESSAGE, ...), bounded.
#
# Source contract, not runtime proof: target-PID ActivateEx + exact
# Unicode readback in CI/PC remain the typing proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" store_text)
file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "ready-barrier contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

# 1: publish at the end of ActivateEx, after compartment sync.
string(FIND "${tsf_text}" "SyncKeyboardOpenCloseCompartment();" sync_at)
string(FIND "${tsf_text}" "PublishTargetReady(" publish_at)
if(sync_at EQUAL -1 OR publish_at EQUAL -1 OR NOT sync_at LESS publish_at)
  message(FATAL_ERROR
    "ready-barrier contract broken: ready token must publish after compartment sync in ActivateEx")
endif()
require_contains("${tsf_text}" "GetCurrentProcessId(), GetCurrentThreadId()"
                 "ready token must carry the target pid+tid")

# 2: Deactivate CAS-clears only its own token.
require_contains("${tsf_text}" "ClearTargetReadyIfOwnThread(GetCurrentProcessId()"
                 "Deactivate must clear its own ready token")

# 3: host bounded wait on the token before re-activating.
require_contains("${main_text}" "TargetThreadIsReady("
                 "host must check the ready token instead of blind retry")
require_contains("${main_text}" "kForegroundRetryDelaysMs"
                 "bounded wait chain must stay bounded")

# 4: message-only watcher windows get a direct PostMessage.
require_contains("${store_text}" "FindWindowExW(HWND_MESSAGE"
                 "NotifySettingsChanged must reach message-only watcher windows")
require_contains("${tsf_text}" "HWND_MESSAGE"
                 "settings watcher window stays message-only")

message(STATUS "ready-barrier contract holds")
