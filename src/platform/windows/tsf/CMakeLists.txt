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

add_library(SubornoTSF SHARED
  DllMain.cpp
  Globals.cpp
  Register.cpp
  Server.cpp
  SettingsStore.cpp
  SubornoTSF.cpp
  SubornoTSF.rc
  SubornoTSF.def
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry/RegKey.cpp"
  display/CandidateWindow.cpp
  display/DisplayAttribute.cpp
  languagebar/LanguageBar.cpp
)
target_link_libraries(SubornoTSF PRIVATE
  suborno_engine
  ole32 oleaut32 user32 gdi32 shell32 advapi32 comctl32 msctf
)
target_compile_definitions(SubornoTSF PRIVATE
  UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
  _CRT_SECURE_NO_WARNINGS
)
target_include_directories(SubornoTSF PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/display"
  "${CMAKE_CURRENT_SOURCE_DIR}/languagebar"
  "${CMAKE_SOURCE_DIR}/src/platform/windows/registry"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/src/core/common"
  "${CMAKE_SOURCE_DIR}/src/core/phonetic"
  "${CMAKE_SOURCE_DIR}/src/core/unicode"
)
set_target_properties(SubornoTSF PROPERTIES
  PREFIX ""
  OUTPUT_NAME "SubornoTSF"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
suborno_configure_cpp_target(SubornoTSF)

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
install(FILES
  "${CMAKE_SOURCE_DIR}/resources/fonts/NotoSansBengali.ttf"
  "${CMAKE_SOURCE_DIR}/resources/fonts/OFL.txt"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/assets/fonts"
)
