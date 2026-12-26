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

file(READ "${SOURCE_ROOT}/apps/installer/main.cpp" installer_text)
file(READ "${SOURCE_ROOT}/apps/desktop/SettingsWindow.cpp" settings_text)
file(READ "${SOURCE_ROOT}/apps/desktop/WelcomeWindow.cpp" welcome_text)
file(READ "${SOURCE_ROOT}/apps/desktop/AboutWindow.cpp" about_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SettingsStore.cpp" store_text)
file(READ "${SOURCE_ROOT}/src/platform/windows/tsf/SubornoTSF.cpp" tsf_text)
file(READ "${SOURCE_ROOT}/tests/e2e/scripts/audit_native_surfaces.ps1" audit_text)
file(READ "${SOURCE_ROOT}/tests/e2e/scripts/run_e2e.ps1" run_e2e_text)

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

# Installer reference drawing: rounded cards, pill buttons, installing
# checklist, desktop/delete-all checkboxes and update notification.
foreach(needle IN ITEMS
    "fillRounded"
    "drawButtons"
    "drawCheck"
    "drawFlowers"
    "drawKeyboardBackdrop"
    "প্রোগ্রাম ফাইল কপি হচ্ছে"
    "বাংলা অভিধান যোগ হচ্ছে"
    "কেন সুবর্ণ বেছে নেবেন"
    "সহজ টাইপিং"
    "স্মার্ট সাজেশন"
    "সব অ্যাপে চলে"
    "ডেস্কটপে সুবর্ণের আইকন রাখুন"
    "আমার সেটিংস ও ব্যক্তিগত শব্দভাণ্ডার মুছে ফেলুন"
    "bool deleteData = false"
    "bool desktopIcon = false"
    "নতুন আপডেট এসেছে"
    "এখন আপডেট করুন"
    "পুনরায় চালু করার প্রয়োজন নেই"
    "আমার"
    "সংস্করণ"
    "confetti"
    "applyTheme"
    "WM_DPICHANGED")
  require_contains("${installer_text}" "${needle}"
                   "installer reference UI must keep ${needle}")
endforeach()
require_not_contains("${installer_text}" "২.০"
                     "mockup version must not ship")
require_not_contains("${installer_text}" "Ctrl+Alt+B"
                     "shortcut must not be shown in installer")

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
foreach(needle IN ITEMS
    "হালকা (Light)"
    "গাঢ় (Dark)"
    "সবুজ (Green)"
    "শেষ অবস্থা"
    "লম্বালম্বি"
    "আড়াআড়ি"
    "সব জায়গায় একই"
    "টি পরামর্শ")
  require_contains("${settings_text}" "${needle}"
                   "settings dropdown values must stay Bangla: ${needle}")
endforeach()
require_not_contains("${settings_text}" " candidates"
                     "settings candidate count must not be English")
require_not_contains("${settings_text}" "github.com"
                     "settings help must not link to GitHub")

# Settings P0 (screenshot audit 2026-12-25): the suggestion/autocorrect
# toggle row must end above the orientation/candidates labels, the
# report copy/email actions belong only to the Bug Report and Contact
# help pages (never Privacy/Help/About), and About carries the slogan
# with Bangla labels. Geometry lives in named constants so this check
# parses numbers, not paint order.
foreach(const_name IN ITEMS
    kInterfaceSuggestionRowTop
    kInterfaceOrientationLabelTop
    kInterfaceRowHeight)
  string(REGEX MATCH "${const_name} = ([0-9]+)" _match "${settings_text}")
  if(NOT CMAKE_MATCH_1)
    set(contract_failures
        "${contract_failures}\n  - settings geometry constant missing: ${const_name}")
  else()
    set(${const_name}_value "${CMAKE_MATCH_1}")
  endif()
endforeach()
if(DEFINED kInterfaceSuggestionRowTop_value
   AND DEFINED kInterfaceOrientationLabelTop_value
   AND DEFINED kInterfaceRowHeight_value)
  math(EXPR suggestion_row_bottom
       "${kInterfaceSuggestionRowTop_value} + ${kInterfaceRowHeight_value}")
  if(suggestion_row_bottom GREATER kInterfaceOrientationLabelTop_value)
    set(contract_failures
        "${contract_failures}\n  - suggestion row bottom ${suggestion_row_bottom} overlaps orientation label top ${kInterfaceOrientationLabelTop_value}")
  endif()
endif()
require_contains("${settings_text}" "HelpPageHasReportActions(helpPage_)"
                 "help copy/email actions must be gated per help page")
foreach(needle IN ITEMS
    "ভাষা আমার অধিকার"
    "সুবর্ণ সম্পর্কে"
    "হালনাগাদ দেখুন")
  require_contains("${about_text}" "${needle}"
                   "about must keep Bangla slogan/label: ${needle}")
endforeach()
require_not_contains("${about_text}" "theke korun"
                     "about must not use Roman Bangla")

# Welcome: falling Bangla letters, reduced-motion gate, timer killed
# on finish/destroy.
foreach(needle IN ITEMS
    "kFalling"
    "SPI_GETCLIENTAREAANIMATION"
    "reduceAnimation"
    "KillTimer(hwnd_, kAnimTimerId)"
    "শুরুর লেআউট বেছে নিন"
    "ভাষা আমার অধিকার, লেখা আমার শক্তি"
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

# Settings MVP P0 batch (2026-12-25): contact address, effective learnt
# clear, and an audit script that cannot PASS on clicks alone.
require_contains("${settings_text}" "jubayerhossainbook@gmail.com"
                 "contact page must show the public contact email")
require_contains("${settings_text}" "kContactEmail"
                 "contact email must be one named constant")
require_not_contains("${settings_text}" "mailto:?"
                     "mailto must carry the contact address, never be empty")
require_contains("${store_text}" "BumpLearntRevision(kLearntChoicesRevisionValue.data())"
                 "learnt clear/save must bump the revision open apps watch")
require_contains("${store_text}" "BumpLearntRevision(kLearntWordsClearRevisionValue.data())"
                 "next-word clear must bump its revision")
require_contains("${tsf_text}" "ReloadLearntStateIfChanged"
                 "TSF must drop in-memory learnt state on external clear")
require_contains("${audit_text}" "Invoke-ToggleGroupAudit"
                 "audit toggles must prove UIA state flip, not clicks")
require_contains("${audit_text}" "toggle_state"
                 "audit UIA snapshots must record toggle state")
require_not_contains("${audit_text}" "clicked twice"
                     "audit must not PASS on click-only evidence")
require_not_contains("${audit_text}" "buttons rendered"
                     "audit must not PASS on rendered-only evidence")
require_contains("${run_e2e_text}" "counts.BLOCKED -gt 0"
                 "BLOCKED audit evidence must fail the gate, not pass")

if(contract_failures)
  message(FATAL_ERROR "reference UI contract failed:${contract_failures}")
endif()
message(STATUS "reference UI contract: all checks passed")
