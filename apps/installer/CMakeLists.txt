# SPDX-FileCopyrightText: 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
# Full custom native installer: custom Win32/Direct2D/DirectWrite UI,
# embedded checksummed payload and Suborno's own install/upgrade/
# uninstall engine. No third-party installer dependency.
include("${CMAKE_SOURCE_DIR}/cmake/SubornoIcon.cmake")
configure_file(SubornoSetup.rc.in
               "${CMAKE_CURRENT_BINARY_DIR}/SubornoSetup.rc" @ONLY)
add_executable(SubornoSetup WIN32 main.cpp InstallerEngine.cpp PayloadArchive.cpp
                                  "${CMAKE_CURRENT_BINARY_DIR}/SubornoSetup.rc")
target_compile_definitions(SubornoSetup PRIVATE UNICODE _UNICODE NOMINMAX
                                                _WIN32_WINNT=0x0A00)
set_target_properties(
  SubornoSetup
  PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
             OUTPUT_NAME "SubornoSetup")
set_source_files_properties(
  "${CMAKE_CURRENT_BINARY_DIR}/SubornoSetup.rc"
  PROPERTIES OBJECT_DEPENDS "${SUBORNO_ICON_PATH};${CMAKE_CURRENT_SOURCE_DIR}/assets/welcome-light.png")
add_dependencies(SubornoSetup SubornoIcon)
target_link_libraries(SubornoSetup PRIVATE user32 gdi32 shell32 advapi32 ole32
                                           d2d1 dwrite windowscodecs)
suborno_configure_cpp_target(SubornoSetup)
if(MSVC)
  # The manifest is embedded via the .rc (type 24); the linker's own
  # manifest generation would duplicate it (CVT1100/LNK1123).
  target_link_options(SubornoSetup PRIVATE /MANIFEST:NO)
endif()
