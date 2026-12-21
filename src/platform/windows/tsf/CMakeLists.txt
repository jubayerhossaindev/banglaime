if(NOT WIN32)
  return()
endif()

add_library(suborno_tsf_support INTERFACE)
target_include_directories(suborno_tsf_support INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/display"
  "${CMAKE_CURRENT_SOURCE_DIR}/languagebar"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/src/core/common"
  "${CMAKE_SOURCE_DIR}/src/core/phonetic"
)

# Language-bar / profile icons (IDIS_SUBORNO, IDI_IME_MODE_ON) use the
# same generated origami স icon as the desktop app and installer (see
# cmake/SubornoIcon.cmake); the per-layout icons stay as committed .ico
# files. The .rc is configured into the binary directory so it can
# reference the generated icon by absolute path.
include("${CMAKE_SOURCE_DIR}/cmake/SubornoIcon.cmake")
configure_file(SubornoTSF.rc "${CMAKE_CURRENT_BINARY_DIR}/SubornoTSF.rc" @ONLY)

set(SUBORNO_TSF_SOURCES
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
  languagebar/LanguageBar.cpp
)

set(SUBORNO_TSF_LIBRARIES
  suborno_engine
  ole32 oleaut32 user32 gdi32 shell32 advapi32 comctl32 uuid
)

set(SUBORNO_TSF_INCLUDE_DIRS
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/display"
  "${CMAKE_CURRENT_SOURCE_DIR}/languagebar"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/src/core/common"
  "${CMAKE_SOURCE_DIR}/src/core/phonetic"
  "${CMAKE_SOURCE_DIR}/src/core/unicode"
)

add_library(SubornoTSF SHARED ${SUBORNO_TSF_SOURCES})
target_link_libraries(SubornoTSF PRIVATE ${SUBORNO_TSF_LIBRARIES})
target_compile_definitions(SubornoTSF PRIVATE
  UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00 _CRT_SECURE_NO_WARNINGS
)
target_include_directories(SubornoTSF PRIVATE ${SUBORNO_TSF_INCLUDE_DIRS})
set_target_properties(SubornoTSF PROPERTIES
  PREFIX ""
  OUTPUT_NAME "SubornoTSF"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
suborno_configure_cpp_target(SubornoTSF)
add_dependencies(SubornoTSF SubornoIcon)

# CI-only copy of the COM server with deterministic unregister failure
# injection. It is EXCLUDE_FROM_ALL and is never installed or packaged.
add_library(SubornoTSFFailureTest SHARED EXCLUDE_FROM_ALL ${SUBORNO_TSF_SOURCES})
target_link_libraries(SubornoTSFFailureTest PRIVATE ${SUBORNO_TSF_LIBRARIES})
target_compile_definitions(SubornoTSFFailureTest PRIVATE
  UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
  _CRT_SECURE_NO_WARNINGS SUBORNO_TSF_ENABLE_FAILURE_INJECTION=1
)
target_include_directories(SubornoTSFFailureTest PRIVATE ${SUBORNO_TSF_INCLUDE_DIRS})
set_target_properties(SubornoTSFFailureTest PROPERTIES
  PREFIX ""
  OUTPUT_NAME "SubornoTSFFailureTest"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
suborno_configure_cpp_target(SubornoTSFFailureTest)
add_dependencies(SubornoTSFFailureTest SubornoIcon)

# Exercise unregister failure propagation, partial cleanup, retry and
# idempotency against the isolated failure-injection DLL.
add_executable(suborno_tsf_unregister_failure_test EXCLUDE_FROM_ALL
  "${CMAKE_SOURCE_DIR}/tests/windows/windows_tsf_unregister_failure.cpp"
  Globals.cpp
)
target_include_directories(suborno_tsf_unregister_failure_test PRIVATE
  ${SUBORNO_TSF_INCLUDE_DIRS}
)
target_link_libraries(suborno_tsf_unregister_failure_test PRIVATE
  ole32 oleaut32 user32 advapi32 shell32 uuid
)
set_target_properties(suborno_tsf_unregister_failure_test PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
suborno_configure_cpp_target(suborno_tsf_unregister_failure_test)

install(TARGETS SubornoTSF RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES
  "${CMAKE_SOURCE_DIR}/resources/dictionaries/ac.json"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/dictionaries"
)
install(FILES
  "${CMAKE_SOURCE_DIR}/resources/layouts/phonetic/bn-khipro.mim"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/layouts"
)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/resources/icons/"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/icons"
  FILES_MATCHING PATTERN "*.ico"
)
install(FILES "${SUBORNO_ICON_PATH}"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/icons"
)
install(FILES
  "${CMAKE_SOURCE_DIR}/resources/fonts/NotoSansBengali.ttf"
  "${CMAKE_SOURCE_DIR}/resources/fonts/OFL.txt"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/fonts"
)
