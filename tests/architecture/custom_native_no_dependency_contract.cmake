# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Regression contract for the owner's 2026-12-26 decision: the installer
# is full custom native with no dependency. A custom window driving a
# silent third-party engine is a failure, not "custom native".

if(NOT DEFINED SOURCE_ROOT)
  get_filename_component(SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
endif()

set(failures "")

function(require_absent_path relative_path label)
  if(EXISTS "${SOURCE_ROOT}/${relative_path}")
    list(APPEND failures "${label} still exists: ${relative_path}")
    set(failures "${failures}" PARENT_SCOPE)
  endif()
endfunction()

function(require_file_contains relative_path needle label)
  if(NOT EXISTS "${SOURCE_ROOT}/${relative_path}")
    list(APPEND failures "${label}: missing ${relative_path}")
    set(failures "${failures}" PARENT_SCOPE)
    return()
  endif()
  file(READ "${SOURCE_ROOT}/${relative_path}" text)
  string(FIND "${text}" "${needle}" found)
  if(found EQUAL -1)
    list(APPEND failures "${label}: ${relative_path} lacks ${needle}")
    set(failures "${failures}" PARENT_SCOPE)
  endif()
endfunction()

require_absent_path("installer/windows/suborno_installer.iss" "Inno script")
require_absent_path("installer/windows/assets/wizard-large.bmp" "Inno wizard asset")
require_absent_path("installer/windows/assets/wizard-large-2x.bmp" "Inno wizard asset")
require_absent_path("installer/windows/assets/wizard-small.bmp" "Inno wizard asset")
require_absent_path("installer/windows/assets/wizard-small-2x.bmp" "Inno wizard asset")
require_absent_path("scripts/build_installer.bat" "Inno build script")
require_absent_path("scripts/draw_installer_flower.py" "Inno asset script")

# Active code/build/CI/test paths must not reference a third-party
# installer engine. Historical audit/report documents are classified
# separately and are not executable dependencies.
set(active_roots
    ".github/workflows"
    "apps"
    "cmake"
    "scripts"
    "src"
    "tests"
    "tools")
set(forbidden_patterns
    "Inno Setup"
    "ISCC"
    "suborno_installer.iss"
    "unins000"
    "Suborno-Setup-engine"
    "--engine="
    "ExecAsOriginalUser"
    "NSIS"
    "WiX"
    "MSIX"
    "Electron"
    "WebView"
    "Qt6"
    "dotnet"
    "--allow-unsafe-install-dir")

foreach(root IN LISTS active_roots)
  file(GLOB_RECURSE active_files LIST_DIRECTORIES false
       "${SOURCE_ROOT}/${root}/*")
  foreach(path IN LISTS active_files)
    if(path STREQUAL "${CMAKE_CURRENT_LIST_FILE}")
      continue()
    endif()
    # Binary assets cannot contain an installer dependency declaration;
    # scanning them as text only creates false positives.
    if(path MATCHES "\\.(ico|png|bmp|ttf|pack|sbd|mim)$")
      continue()
    endif()
    file(READ "${path}" text)
    foreach(pattern IN LISTS forbidden_patterns)
      string(FIND "${text}" "${pattern}" found)
      if(NOT found EQUAL -1)
        file(RELATIVE_PATH relative_path "${SOURCE_ROOT}" "${path}")
        # The native engine must recognize and remove the previous
        # installer's uninstaller during migration. That filename is a
        # legacy cleanup target, not an active dependency.
        if(pattern STREQUAL "unins000" AND
           relative_path STREQUAL "apps/installer/InstallerEngine.cpp")
          continue()
        endif()
        list(APPEND failures
             "active dependency reference '${pattern}' in ${relative_path}")
      endif()
    endforeach()
  endforeach()
endforeach()

require_file_contains("apps/installer/PayloadArchive.h" "SUBORNO-PAYLOAD"
                      "embedded payload format")
require_file_contains("apps/installer/InstallerEngine.h" "RunElevatedWorker"
                      "native installer engine")
require_file_contains("apps/installer/main.cpp" "--elevated-worker"
                      "original-user/elevated phase split")
require_file_contains("apps/installer/main.cpp" "--verify-payload"
                      "payload verification mode")
require_file_contains("tools/payload-pack/main.cpp" "AppendPayload"
                      "own payload packer")
require_file_contains("scripts/build_installer.ps1" "suborno_payload_pack"
                      "native setup packaging")
require_file_contains("CMakeLists.txt" "MultiThreaded"
                      "static CRT / no VC redistributable")

require_file_contains("apps/installer/InstallerEngine.cpp" "SetNamedSecurityInfoW"
                      "protected setup directory ACL hardening")
require_file_contains("apps/installer/InstallerEngine.cpp" "HasReparseAncestor"
                      "install path ancestor reparse check")
require_file_contains("apps/installer/InstallerEngine.cpp" "InstallPathWritableByNonAdmin"
                      "install path ACL check")
require_file_contains("apps/installer/SubornoSetup.manifest" "supportedOS"
                      "Windows version manifest")

if(failures)
  string(REPLACE ";" "\n  - " failure_text "${failures}")
  message(FATAL_ERROR
          "custom_native_no_dependency_contract failed:\n  - ${failure_text}")
endif()

message(STATUS "custom_native_no_dependency_contract: PASS")
