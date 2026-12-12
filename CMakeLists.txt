cmake_minimum_required(VERSION 3.24)
project(SubornoIME VERSION 1.0.6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Portable C++23 Bangla Engine (compiles on Windows MSVC and Linux GCC/Clang)
add_library(suborno_engine STATIC
  src/engine/Unicode.cpp
  src/engine/Dictionary.cpp
  src/engine/BornoPhonetic.cpp
  src/engine/AvroPhonetic.cpp
  src/engine/KhiproEngine.cpp
  src/engine/FixedLayouts.cpp
  src/engine/ImeEngine.cpp
)
target_include_directories(suborno_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(MSVC)
  target_compile_options(suborno_engine PRIVATE /W4 /WX /utf-8 /permissive-)
  target_compile_definitions(suborno_engine PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(suborno_engine PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

# Automated C++23 Unit & Golden Regression Tests
enable_testing()
add_executable(suborno_tests
  tests/test_main.cpp
  tests/test_unicode.cpp
  tests/test_borno_phonetic.cpp
  tests/test_avro_phonetic.cpp
  tests/test_khipro.cpp
  tests/test_fixed_layouts.cpp
  tests/test_ime_engine.cpp
  tests/test_golden_corpus.cpp
)
target_link_libraries(suborno_tests PRIVATE suborno_engine)
target_compile_definitions(suborno_tests PRIVATE
  SUBORNO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)
if(MSVC)
  target_compile_options(suborno_tests PRIVATE /W4 /WX /utf-8 /permissive-)
else()
  target_compile_options(suborno_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SubornoUnitAndRegression COMMAND suborno_tests)

# Windows Native Targets: SubornoTSF.dll + Suborno.exe
if(WIN32)
  add_executable(suborno_tsf_input_smoke
    tests/windows_tsf_input_smoke.cpp
    src/tsf/Globals.cpp
  )
  target_include_directories(suborno_tsf_input_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(suborno_tsf_input_smoke PRIVATE user32 gdi32 ole32 shell32 advapi32)
  target_compile_definitions(suborno_tsf_input_smoke PRIVATE UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
  if(MSVC)
    target_compile_options(suborno_tsf_input_smoke PRIVATE /W4 /WX /utf-8 /permissive-)
  endif()

  add_executable(suborno_tsf_profile_activate
    tests/windows_tsf_profile_activate.cpp
    src/tsf/Globals.cpp
  )
  target_include_directories(suborno_tsf_profile_activate PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(suborno_tsf_profile_activate PRIVATE ole32 oleaut32 shell32 advapi32)
  target_compile_definitions(suborno_tsf_profile_activate PRIVATE UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
  if(MSVC)
    target_compile_options(suborno_tsf_profile_activate PRIVATE /W4 /WX /utf-8 /permissive-)
  endif()

  add_library(SubornoTSF SHARED
    src/tsf/DllMain.cpp
    src/tsf/Server.cpp
    src/tsf/Register.cpp
    src/tsf/Globals.cpp
    src/tsf/RegKey.cpp
    src/tsf/SettingsStore.cpp
    src/tsf/Compartment.cpp
    src/tsf/DisplayAttribute.cpp
    src/tsf/CandidateWindow.cpp
    src/tsf/LanguageBar.cpp
    src/tsf/SubornoTSF.cpp
    src/tsf/SubornoTSF.def
    src/tsf/SubornoTSF.rc
  )
  target_link_libraries(SubornoTSF PRIVATE suborno_engine user32 gdi32 ole32 oleaut32 shell32 advapi32 comctl32)
  target_compile_definitions(SubornoTSF PRIVATE UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
  if(MSVC)
    target_compile_options(SubornoTSF PRIVATE /W4 /WX /utf-8 /permissive-)
  endif()

  add_executable(Suborno WIN32
    src/app/main.cpp
    src/app/ThemeDraw.cpp
    src/app/ThemedMenu.cpp
    src/app/TopbarWindow.cpp
    src/app/SettingsWindow.cpp
    src/app/OskWindow.cpp
    src/app/LayoutEditorWindow.cpp
    src/app/SyncTypeWindow.cpp
    src/app/AboutWindow.cpp
    src/tsf/Globals.cpp
    src/tsf/RegKey.cpp
    src/tsf/SettingsStore.cpp
    src/app/SubornoApp.rc
  )
  target_link_libraries(Suborno PRIVATE suborno_engine user32 gdi32 shell32 advapi32 comctl32 ole32 ws2_32)
  target_compile_definitions(Suborno PRIVATE UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
  if(MSVC)
    target_compile_options(Suborno PRIVATE /W4 /WX /utf-8 /permissive-)
    set_target_properties(Suborno PROPERTIES LINK_FLAGS "/MANIFEST:NO")
  endif()
endif()
