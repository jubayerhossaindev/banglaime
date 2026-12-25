# SPDX-FileCopyrightText: 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
# Custom native installer window (Win32 + Direct2D + DirectWrite).
# Draws the six reference screens and drives the Inno engine silently;
# upgrade safety (rename-then-delete, no block, no restart) stays in
# installer/windows/suborno_installer.iss.
add_executable(SubornoSetup WIN32 main.cpp)
target_compile_definitions(SubornoSetup PRIVATE UNICODE _UNICODE NOMINMAX
                                                _WIN32_WINNT=0x0A00)
set_target_properties(SubornoSetup PROPERTIES RUNTIME_OUTPUT_DIRECTORY
                                              "${CMAKE_BINARY_DIR}")
target_link_libraries(SubornoSetup PRIVATE user32 gdi32 shell32 advapi32 ole32
                                           d2d1 dwrite windowscodecs)
suborno_configure_cpp_target(SubornoSetup)
