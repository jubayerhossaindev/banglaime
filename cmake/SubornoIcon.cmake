# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# The origami স app icon is generated at build time from embedded PNG
# renders of resources/icons/suborno.svg (text-only repository tooling
# cannot commit the binary .ico). The desktop app (tray/window), the TSF
# DLL (language bar / profile) and the installer all use this one
# generated file, so the icon artwork lives in exactly one place.
# Include this module from every directory whose .rc references
# @SUBORNO_ICON_PATH_RC@, and add_dependencies(<target> SubornoIcon).
if(NOT TARGET SubornoIcon)
  add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/generated/suborno.ico"
    COMMAND
      powershell.exe -NoProfile -ExecutionPolicy Bypass -File
      "${CMAKE_SOURCE_DIR}/scripts/windows/generate_suborno_icon.ps1" -OutputPath
      "${CMAKE_BINARY_DIR}/generated/suborno.ico"
    DEPENDS "${CMAKE_SOURCE_DIR}/scripts/windows/generate_suborno_icon.ps1"
            "${CMAKE_SOURCE_DIR}/resources/icons/suborno.svg"
    COMMENT "Generating Suborno origami icon"
    VERBATIM)
  add_custom_target(
    SubornoIcon
    DEPENDS "${CMAKE_BINARY_DIR}/generated/suborno.ico"
    COMMENT "Generating Suborno origami icon")
endif()

set(SUBORNO_ICON_PATH "${CMAKE_BINARY_DIR}/generated/suborno.ico")
file(TO_CMAKE_PATH "${SUBORNO_ICON_PATH}" SUBORNO_ICON_PATH_RC)
