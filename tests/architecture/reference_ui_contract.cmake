# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract (reference images 2026-12-25): the app and the
# installer must keep the reference look -- pill buttons, rounded
# light-green cards, installing checklist with percent, uninstall
# delete-all checkbox (unchecked by default), easy-Bangla Settings
# labels, and a Welcome with falling Bangla letters that respect
# reduced motion. Merging feature/mvp-settings must not drop either
# side: update card AND welcome/reset/export/import, help pages AND
# suggestion/autocorrect/accessibility controls.
#
# Source contract, not visual proof: CI screenshots and a real-PC
# look are the visual evidence; this only stops silent regressions.

if(NOT DEFINED SOURCE_ROOT)
  set(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()

file(READ "${SOURCE_ROOT}/installer/windows/suborno_installer.iss" installer_text)
file(READ "${SOURCE_ROOT}/apps/desktop/SettingsWindow.cpp" settings_text)
file(READ "${SOURCE_ROOT}/apps/desktop/WelcomeWindow.cpp" welcome_text)
file(READ "${SOURCE_ROOT}/apps/desktop/main.cpp" host_text)
file(READ "${SOURCE_ROOT}/src/installer/SubornoTsfCleanup.cpp" cleanup_text)
file(READ "${SOURCE_ROOT}/src/core/common/Types.h" types_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" store_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" dll_text)

set(contract_failures "")

function(require_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(found_at EQUAL -1)
    set(contract_failures
        "${contract_failures}\n  - ${label} (missing: ${needle})"
        PARENT_SCOPE)
  endif()
endfunction()

function(require_not_contains text needle label)
  string(FIND "${text}" "${needle}" found_at)
  if(NOT found_at EQUAL -1)
    set(contract_failures
        "${contract_failures}\n  - ${label} (forbidden: ${needle})"
        PARENT_SCOPE)
  endif()
endfunction()

# Installer reference drawing: rounded cards, pill buttons forwarding
# to Inno's own buttons, installing checklist, uninstall checkbox.
foreach(needle IN ITEMS
    "CreateRoundRectRgn"
    "MakePill"
    "PillNextClick"
    "WizardForm.NextButton.OnClick"
    "CurInstallProgressChanged"
    "প্রোগ্রাম ফাইল কপি হচ্ছে"
    "বাংলা অভিধান যোগ হচ্ছে"
    "কেন সুবর্ণ বেছে নেবেন"
    "সহজ টাইপিং"
    "স্মার্ট সাজেশন"
    "সব অ্যাপে চলে"
    "UninstallDeleteCheck"
    "আমার সেটিংস ও ব্যক্তিগত শব্দভাণ্ডার মুছে ফেলুন"
    "UninstallDeleteCheck.Checked := False"
    "UninstallCancelledByUser"
    "AlwaysRestart=no"
    "CloseApplications=no")
  require_contains("${installer_text}" "${needle}"
                   "installer reference UI must keep ${needle}")
endforeach()

# Inno's TNewStaticText has no Transparent property (ISCC: Unknown
# identifier 'TRANSPARENT', CI run 51782225861 line 392); labels on
# pill/card panels must paint the panel colour instead.
require_not_contains("${installer_text}" ".Transparent"
                     "TNewStaticText has no Transparent property in Inno")
require_contains("${installer_text}" "LabelOut.Color := BgColor"
                 "pill label must paint the pill colour")
require_contains("${installer_text}" "PillNextLabel.Color := PillNext.Color"
                 "pill label colour must follow enabled/disabled sync")
# TSetupForm has no ModalResult in Inno scripting either (only
# TButton does; ISCC run 51792947523 line 1598): the uninstall form
# closes via a confirmed flag + Close, X-button means cancel.
require_not_contains("${installer_text}" "UninstallForm.ModalResult"
                     "TSetupForm has no ModalResult property in Inno")
require_contains("${installer_text}" "UninstallConfirmed := True"
                 "uninstall OK must set the confirmed flag")

# Settings: both merge sides survive, labels in easy Bangla, no
# repository link on the help surface.
foreach(needle IN ITEMS
    "Z_UPDATE_NOW"
    "Z_BTN_WELCOME"
    "Z_BTN_RESET"
    "Z_BTN_EXPORT"
    "Z_BTN_IMPORT"
    "Z_DD_DEFAULT_LAYOUT"
    "Z_CHK_SUGGESTION"
    "Z_CHK_AUTOCORRECT"
    "Z_DD_CANDIDATE_COUNT"
    "Z_CHK_TOPBAR_VISIBLE"
    "Z_DD_OSK_SIZE"
    "Z_CHK_LARGE_TEXT"
    "Z_CHK_REDUCE_ANIMATION"
    "Z_BTN_LEARNT_CLEAR"
    "সমস্যা জানান"
    "যোগাযোগ"
    "গোপনীয়তা"
    "সাধারণ"
    "চেহারা"
    "টপ বার"
    "সংরক্ষণ"
    "বাতিল")
  require_contains("${settings_text}" "${needle}"
                   "settings must keep ${needle}")
endforeach()
# Taskbar indicator honesty: no documented API hides ENG/বাং, so the
# Settings button opens Windows' own page with easy-Bangla guidance,
# and the legacy-bar toggle must not claim to hide the taskbar one.
foreach(needle IN ITEMS
    "Z_BTN_TASKBAR_SETTINGS"
    "ms-settings:taskbar"
    "Taskbar সেটিংস খুলুন"
    "সুবর্ণ নিজে ENG/বাং লুকাতে পারে না"
    "Turn system icons on"
    "Input Indicator বন্ধ করুন"
    "পুরোনো ভাষা-বার লুকান")
  require_contains("${settings_text}" "${needle}"
                   "taskbar indicator guidance must keep ${needle}")
endforeach()
# Experimental taskbar-hide: opt-in, off by default, labelled
# experimental with the all-languages warning; previous Windows state
# saved before applying and restored on opt-out/uninstall; the
# legacy-bar-ON apply lives in the host exe, never the TSF DLL.
foreach(needle IN ITEMS
    "Taskbar-এর ENG/বাং লুকানোর চেষ্টা (পরীক্ষামূলক)"
    "সব ভাষার indicator-এ প্রভাব ফেলতে পারে"
    "hideTaskbarIndicatorExperimental")
  require_contains("${settings_text}" "${needle}"
                   "experimental taskbar hide must keep ${needle}")
endforeach()
require_contains("${types_text}" "hideTaskbarIndicatorExperimental = false"
                 "experimental taskbar hide must default off")
foreach(needle IN ITEMS
    "ApplyExperimentalTaskbarHide"
    "PreviousLangBarShowStatusExisted"
    "PreviousLegacyLanguageBarEnabled"
    "SPI_SETSYSTEMLANGUAGEBAR")
  require_contains("${host_text}" "${needle}"
                   "host experimental apply must keep ${needle}")
endforeach()
require_contains("${cleanup_text}" "HideTaskbarIndicatorExperimental"
                 "uninstall restore must clear the experimental opt-in")
require_contains("${cleanup_text}" "PreviousLangBarShowStatusExisted"
                 "uninstall restore must read the saved previous state")
require_not_contains("${dll_text}" "ApplyExperimentalTaskbarHide"
                     "experimental apply must not be in the TSF DLL")
require_not_contains("${store_text}" "ApplyExperimentalTaskbarHide"
                     "experimental apply must not be in the shared store")

require_not_contains("${settings_text}" "Taskbar-এ ENG লেখা লুকান"
                     "legacy toggle must not claim to hide taskbar ENG")

require_not_contains("${settings_text}" "github.com"
                     "settings help must not link to GitHub")

# Welcome: falling Bangla letters, reduced-motion gate, timer killed
# on finish/destroy.
foreach(needle IN ITEMS
    "kFalling"
    "SPI_GETCLIENTAREAANIMATION"
    "reduceAnimation"
    "KillTimer(hwnd_, kAnimTimerId)"
    "বাংলা কীবোর্ড"
    "ভাষা আমার অধিকার"
    "লেখা আমার শক্তি"
    "DrawLily"
    "DrawKeyboardBackdrop"
    "শুরু করুন")
  require_contains("${welcome_text}" "${needle}"
                   "welcome must keep ${needle}")
endforeach()
foreach(needle IN ITEMS "Borno" "Ctrl+Alt+B" [=[L"IME"]=])
  require_not_contains("${welcome_text}" "${needle}"
                       "welcome must not show ${needle}")
endforeach()

if(contract_failures)
  message(FATAL_ERROR "reference UI contract failed:${contract_failures}")
endif()
message(STATUS "reference UI contract: all checks passed")
