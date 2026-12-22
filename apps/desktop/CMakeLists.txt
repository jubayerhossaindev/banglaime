add_executable(Suborno WIN32
  main.cpp
  AccessibilityProvider.cpp
  "${CMAKE_SOURCE_DIR}/src/platform/windows/tsf/Globals.cpp"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/tsf/SettingsStore.cpp"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry/RegKey.cpp"
  ThemeDraw.cpp
  ThemedMenu.cpp
  TopbarWindow.cpp
  SettingsWindow.cpp
  OskWindow.cpp
  LayoutEditorWindow.cpp
  SyncTypeWindow.cpp
  AboutWindow.cpp
  WelcomeWindow.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/SubornoApp.rc"
)

# The origami স app icon is generated at build time from embedded PNG
# renders of resources/icons/suborno.svg (text-only repository tooling
# cannot commit the binary .ico). Tray, window and installer icons all
# come from this one generated file.
set(SUBORNO_ICON_PATH "${CMAKE_BINARY_DIR}/generated/suborno.ico")
add_custom_command(
  OUTPUT "${SUBORNO_ICON_PATH}"
  COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
          -File "${CMAKE_SOURCE_DIR}/scripts/windows/generate_suborno_icon.ps1"
          -OutputPath "${SUBORNO_ICON_PATH}"
  DEPENDS "${CMAKE_SOURCE_DIR}/scripts/windows/generate_suborno_icon.ps1"
          "${CMAKE_SOURCE_DIR}/resources/icons/suborno.svg"
  COMMENT "Generating Suborno origami icon"
  VERBATIM
)
add_custom_target(SubornoIcon DEPENDS "${SUBORNO_ICON_PATH}")
file(TO_CMAKE_PATH "${SUBORNO_ICON_PATH}" SUBORNO_ICON_PATH_RC)
configure_file(SubornoApp.rc "${CMAKE_CURRENT_BINARY_DIR}/SubornoApp.rc" @ONLY)
# The resource compiler reads the generated .ico, so the .rc compilation
# must wait for the icon custom command; a target-level dependency alone
# does not order it before the .rc step on every generator.
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/SubornoApp.rc"
  PROPERTIES OBJECT_DEPENDS "${SUBORNO_ICON_PATH}")

target_include_directories(Suborno PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/src/platform/windows"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/src/core/common"
  "${CMAKE_SOURCE_DIR}/src/core/phonetic"
)
target_compile_definitions(Suborno PRIVATE
  UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
)
set_target_properties(Suborno PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
target_link_libraries(Suborno PRIVATE
  suborno_engine suborno_tsf_support
  user32 gdi32 shell32 advapi32 comctl32 ole32 oleaut32 uiautomationcore ws2_32
)
suborno_configure_cpp_target(Suborno)

install(TARGETS Suborno RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(MSVC)
  set_target_properties(Suborno PROPERTIES LINK_FLAGS "/MANIFEST:NO")
endif()

add_dependencies(Suborno SubornoIcon)
