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

# Tray, window and installer icons come from the one generated origami
# স icon (see cmake/SubornoIcon.cmake).
include("${CMAKE_SOURCE_DIR}/cmake/SubornoIcon.cmake")
configure_file(SubornoApp.rc "${CMAKE_CURRENT_BINARY_DIR}/SubornoApp.rc" @ONLY)

target_include_directories(Suborno PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/src/platform/windows"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/src/core/common"
  "${CMAKE_SOURCE_DIR}/src/core/phonetic"
  "${CMAKE_SOURCE_DIR}/src/presentation/windows"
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
