# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for slice P (StartAs semantics + sink guards):
#   1. StartAs is a session-start preference. The host applies it once
#      at startup and persists it in both directions; the TSF DLL must
#      never re-apply it per ActivateEx (that forced imeEnabled in
#      memory only: registry on / memory off for StartAs=English, and
#      Bangla revived in every new app after a deliberate English
#      choice for StartAs=Bangla). Persisted settings are the mode
#      truth in every thread.
#   2. StartAs is resolved only at host startup, and LastState means
#      the last persisted mode in both directions (it used to force
#      Bangla on in the host and, via a per-activation startAs check,
#      in every new app after a deliberate English choice). The TSF DLL
#      never reads startAs; an explicit deliberate-context switch back
#      to Suborno wins over the startup preference.
#   3. No English/Bangla learning sink may persist a global mode
#      choice guardlessly. The profile-activation sink's English-
#      layout branch used to persist English with no own-host or
#      foreground guard, so Top Bar / focus churn in the host thread
#      or background session-activation fan-out flipped the global
#      mode. Every PersistProfileChoice site needs the own-host +
#      foreground/gesture guard.
#
# Source contract, not runtime proof: the Windows E2E mode-startup
# legs (StartAs=0 repair, StartAs=English respected) and Win+Space
# legs plus the PC test are the runtime proof.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" main_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.h" tsf_header)

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    message(FATAL_ERROR "StartAs/sink-guard contract broken: ${label} (missing: ${needle})")
  endif()
endfunction()

function(require_absent text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    message(FATAL_ERROR "StartAs/sink-guard contract broken: ${label} (found: ${needle})")
  endif()
endfunction()

# 1: no per-ActivateEx StartAs/layout override in the TSF DLL.
require_absent("${tsf_text}" "isInitialActivation"
               "ReloadSettings must not take an initial-activation override flag")
require_absent("${tsf_header}" "isInitialActivation"
               "ReloadSettings declaration must not take an override flag")
require_absent("${tsf_text}" "st.imeEnabled = false"
               "TSF reload must not force mode off in memory (StartAs=English)")
require_absent("${tsf_text}" "st.imeEnabled = true"
               "TSF reload must not force mode on in memory (StartAs=Bangla)")
require_absent("${tsf_text}" "st.currentLayout = suborno::engine::LayoutId::BornoPhonetic"
               "TSF reload must not reset the layout per activation")

# 1: host applies StartAs once at session start via the one resolver
# (LastState = last state), and seeds SettingsRevision on every normal
# startup, not only when the mode changed or at install provisioning.
require_contains("${main_text}" "ResolveStartAsImeEnabled(settings_.startAs, settings_.imeEnabled)"
                 "host must resolve StartAs once at startup, LastState meaning last state")
require_contains("${main_text}" "EnsureSettingsRevisionSeeded(settings_)"
                 "normal host startup must seed a missing/odd SettingsRevision")
require_absent("${main_text}" "startAs != suborno::engine::StartAsMode::English"
               "host must not force Bangla for LastState")

# 2: the TSF DLL never consults StartAs per activation; explicit
# deliberate-context choice wins over the startup preference.
require_absent("${tsf_text}" ".startAs"
               "TSF activation paths must not re-apply StartAs per activation")

# 3: deliberate-switch guard exists and covers the English sinks.
require_contains("${tsf_text}" "bool IsDeliberateSwitchContext(ULONGLONG winSpaceGestureTick)"
                 "own-host + foreground/gesture guard helper must exist")
require_contains("${tsf_text}" "ignored (own-host/background)"
                 "English-layout sink must trace the guarded-out case, not persist")
require_absent("${tsf_text}" "Guardless:" "no sink may persist a mode choice guardlessly")

# 3: the deliberate-switch guard lives inside PersistProfileChoice,
# identical on every path, and every call site passes the gesture tick
# to it (no divergent per-site own-host/foreground/Win pre-guards).
require_contains("${tsf_text}" "bool PersistProfileChoice(bool banglaMode, const char *caller,"
                 "PersistProfileChoice must take the gesture tick for its internal guard")
require_contains("${tsf_text}" "if (!IsDeliberateSwitchContext(winSpaceGestureTick)) {"
                 "PersistProfileChoice guard must be inside the function")
string(REGEX MATCHALL "PersistProfileChoice\\((true|false)," choice_calls "${tsf_text}")
list(LENGTH choice_calls choice_call_count)
if(choice_call_count EQUAL 0)
  message(FATAL_ERROR "StartAs/sink-guard contract broken: no PersistProfileChoice sites found")
endif()
string(REGEX MATCHALL "PersistProfileChoice\\((true|false), \"[^\"]+\", winSpaceGestureTick_\\)"
       guarded_calls "${tsf_text}")
list(LENGTH guarded_calls guarded_call_count)
set(guarded_total ${guarded_call_count})
if(NOT guarded_total EQUAL choice_call_count)
  message(
    FATAL_ERROR
      "StartAs/sink-guard contract broken: ${choice_call_count} PersistProfileChoice sites but only ${guarded_total} pass the gesture tick to the internal guard"
  )
endif()

message(STATUS "StartAs/sink-guard contract OK (${choice_call_count} guarded choice sites)")
