# Copyright (C) 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Build definition for the TSF text-service DLL and its test doubles.
# Everything here is Windows-only; on other platforms the directory is a
# no-op so the portable engine and tests configure unchanged.

if(NOT WIN32)
  return()
endif()

# Header search paths shared by consumers of the TSF support headers.
# The DLL itself additionally sees the Unicode helpers.
set(_tsf_support_include_dirs
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/display"
    "${CMAKE_CURRENT_SOURCE_DIR}/languagebar"
    "${CMAKE_SOURCE_DIR}/src/platform/windows"
    "${CMAKE_SOURCE_DIR}/src/platform/windows/registry"
    "${CMAKE_SOURCE_DIR}/src/core"
    "${CMAKE_SOURCE_DIR}/src/core/common"
    "${CMAKE_SOURCE_DIR}/src/core/phonetic")
set(_tsf_include_dirs ${_tsf_support_include_dirs} "${CMAKE_SOURCE_DIR}/src/core/unicode")

# Header-only target other Windows code links to pick up the paths above.
add_library(suborno_tsf_support INTERFACE)
target_include_directories(suborno_tsf_support INTERFACE ${_tsf_support_include_dirs})

# Language-bar / profile icons (IDIS_SUBORNO, IDI_IME_MODE_ON) use the
# same generated origami স icon as the desktop app and installer (see
# cmake/SubornoIcon.cmake); the per-layout icons stay as committed .ico
# files. The .rc is configured into the binary directory so it can
# reference the generated icon by absolute path.
include("${CMAKE_SOURCE_DIR}/cmake/SubornoIcon.cmake")
configure_file(SubornoTSF.rc "${CMAKE_CURRENT_BINARY_DIR}/SubornoTSF.rc" @ONLY)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/SubornoTSF.rc"
                            PROPERTIES OBJECT_DEPENDS "${SUBORNO_ICON_PATH}")

# One source list feeds both the shipping DLL and its failure-injection
# twin, so the twin can never drift from the code it stands in for. The
# resource script and module-definition file ride along: icons and the
# version block from the former, the four COM exports from the latter.
set(_tsf_sources
    DllMain.cpp
    Globals.cpp
    Register.cpp
    Server.cpp
    SettingsStore.cpp
    SubornoTSF.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/SubornoTSF.rc"
    SubornoTSF.def
    "${CMAKE_SOURCE_DIR}/src/platform/windows/registry/RegKey.cpp"
    display/CandidateWindow.cpp
    display/DisplayAttribute.cpp
    languagebar/LanguageBar.cpp)

# Engine first, then the Windows libraries the text service calls: COM,
# windowing, shell, registry and common controls.
set(_tsf_link_libraries
    suborno_engine
    ole32
    oleaut32
    user32
    gdi32
    shell32
    advapi32
    comctl32
    uuid)

# Defines every TSF binary is built with: Unicode, no min/max macros,
# Windows 10 API surface, and the CRT's secure-function warnings muted.
set(_tsf_compile_definitions UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00 _CRT_SECURE_NO_WARNINGS)

# Creates one flavour of the text-service DLL. Options:
#   EXCLUDE_FROM_ALL      build only when asked for by name
#   EXTRA_DEFINITIONS ... defines beyond the shared set above
# The output file is named explicitly with no prefix, and lands in the
# build root where the installer and the tests look for it.
function(suborno_add_tsf_library target output_name)
  cmake_parse_arguments(PARSE_ARGV 2 arg "EXCLUDE_FROM_ALL" "" "EXTRA_DEFINITIONS")

  set(exclusion "")
  if(arg_EXCLUDE_FROM_ALL)
    set(exclusion EXCLUDE_FROM_ALL)
  endif()

  add_library(${target} SHARED ${exclusion} ${_tsf_sources})
  target_link_libraries(${target} PRIVATE ${_tsf_link_libraries})
  target_compile_definitions(${target} PRIVATE ${_tsf_compile_definitions} ${arg_EXTRA_DEFINITIONS})
  target_include_directories(${target} PRIVATE ${_tsf_include_dirs})
  set_target_properties(
    ${target}
    PROPERTIES PREFIX ""
               OUTPUT_NAME "${output_name}"
               RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  suborno_configure_cpp_target(${target})
  add_dependencies(${target} SubornoIcon)
endfunction()

# The shipping text service.
suborno_add_tsf_library(SubornoTSF "SubornoIME")

# CI-only twin with deterministic unregister-failure injection, used to
# prove partial cleanup, retry and idempotency. Built on demand only;
# never installed or packaged.
suborno_add_tsf_library(SubornoTSFFailureTest "SubornoTSFFailureTest" EXCLUDE_FROM_ALL
                        EXTRA_DEFINITIONS SUBORNO_TSF_ENABLE_FAILURE_INJECTION=1)

# Driver that exercises the failure-injection DLL. It links the globals
# translation unit directly for the shared state it inspects, and only
# the Windows libraries it calls itself.
add_executable(suborno_tsf_unregister_failure_test EXCLUDE_FROM_ALL
               "${CMAKE_SOURCE_DIR}/tests/windows/windows_tsf_unregister_failure.cpp" Globals.cpp)
target_include_directories(suborno_tsf_unregister_failure_test PRIVATE ${_tsf_include_dirs})
target_link_libraries(suborno_tsf_unregister_failure_test PRIVATE ole32 oleaut32 user32 advapi32
                                                                  shell32 uuid)
set_target_properties(
  suborno_tsf_unregister_failure_test
  PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
suborno_configure_cpp_target(suborno_tsf_unregister_failure_test)

# Install layout: the DLL in the binary directory, with the dictionary,
# keyboard layout, icons and Bengali font in the asset folders the
# runtime resolves relative to it.
install(TARGETS SubornoTSF RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES "${SUBORNO_AUTOCORRECT_SBD}"
        DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/dictionaries")
# ac.json still ships in this batch only because the windows-msvc
# workflow asserts its presence and workflow files cannot be pushed
# by the GitHub App; the runtime reads autocorrect.sbd first and
# only falls back to ac.json on an install without the .sbd.
install(FILES "${CMAKE_SOURCE_DIR}/resources/dictionaries/ac.json"
        DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/dictionaries")
install(FILES "${CMAKE_SOURCE_DIR}/resources/layouts/phonetic/bn-khipro.mim"
        DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/layouts")
install(
  DIRECTORY "${CMAKE_SOURCE_DIR}/resources/icons/"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/icons"
  FILES_MATCHING
  PATTERN "*.ico")
install(FILES "${SUBORNO_ICON_PATH}" DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/icons")
install(FILES "${CMAKE_SOURCE_DIR}/resources/fonts/NotoSansBengali.ttf"
              "${CMAKE_SOURCE_DIR}/resources/fonts/OFL.txt"
        DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/fonts")
