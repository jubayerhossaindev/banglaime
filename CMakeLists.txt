cmake_minimum_required(VERSION 3.24)

# Use CMake's first-class MSVC runtime selection before project() enables C++.
# Release uses /MT; Debug uses /MTd. This setting is inherited by every target.
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(SubornoIME VERSION 1.0.8 LANGUAGES CXX)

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
    src/tsf/ProfileActivation.cpp
  )
  target_include_directories(suborno_tsf_profile_activate PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(suborno_tsf_profile_activate PRIVATE ole32 oleaut32 shell32 advapi32)
  target_compile_definitions(suborno_tsf_profile_activate PRIVATE
    UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00 SUBORNO_TSF_TESTING=1
  )
  if(MSVC)
    target_compile_options(suborno_tsf_profile_activate PRIVATE /W4 /WX /utf-8 /permissive-)
  endif()

  add_executable(suborno_settings_store_transaction_test
    tests/windows_settings_store_transaction.cpp
    src/tsf/SettingsStore.cpp
    src/tsf/RegKey.cpp
  )
  target_include_directories(suborno_settings_store_transaction_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
  )
  target_link_libraries(suborno_settings_store_transaction_test PRIVATE
    user32 shell32 advapi32
  )
  target_compile_definitions(suborno_settings_store_transaction_test PRIVATE
    UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
  )
  if(MSVC)
    target_compile_options(suborno_settings_store_transaction_test PRIVATE
      /W4 /WX /utf-8 /permissive-
    )
  endif()
  add_test(
    NAME SubornoWindowsSettingsStoreTransaction
    COMMAND suborno_settings_store_transaction_test
  )

  set(SUBORNO_TSF_SOURCES
    src/tsf/DllMain.cpp
    src/tsf/Server.cpp
    src/tsf/Register.cpp
    src/tsf/Globals.cpp
    src/tsf/RegKey.cpp
    src/tsf/SettingsStore.cpp
    src/tsf/Compartment.cpp
    src/tsf/LanguageBar.cpp
    src/tsf/DisplayAttribute.cpp
    src/tsf/CandidateWindow.cpp
    src/tsf/SubornoTSF.cpp
    src/tsf/SubornoTSF.def
    src/tsf/SubornoTSF.rc
  )

  function(configure_suborno_tsf_target target_name)
    target_link_libraries(${target_name} PRIVATE
      suborno_engine user32 gdi32 ole32 oleaut32 shell32 advapi32 comctl32
    )
    target_compile_definitions(${target_name} PRIVATE
      UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
    )
    if(MSVC)
      target_compile_options(${target_name} PRIVATE /W4 /WX /utf-8 /permissive-)
    endif()
  endfunction()

  add_library(SubornoTSF SHARED ${SUBORNO_TSF_SOURCES})
  configure_suborno_tsf_target(SubornoTSF)

  # CI-only failure-injection DLL; excluded from normal builds and never shipped.
  add_library(SubornoTSFFailureTest SHARED EXCLUDE_FROM_ALL ${SUBORNO_TSF_SOURCES})
  set_target_properties(SubornoTSFFailureTest PROPERTIES OUTPUT_NAME "SubornoTSFFailureTest")
  configure_suborno_tsf_target(SubornoTSFFailureTest)
  target_compile_definitions(SubornoTSFFailureTest PRIVATE
    SUBORNO_TSF_ENABLE_FAILURE_INJECTION=1
  )

  add_executable(suborno_tsf_unregister_failure_test EXCLUDE_FROM_ALL
    tests/windows_tsf_unregister_failure.cpp
    src/tsf/Globals.cpp
  )
  target_include_directories(suborno_tsf_unregister_failure_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
  )
  target_link_libraries(suborno_tsf_unregister_failure_test PRIVATE
    ole32 oleaut32 shell32 advapi32
  )
  target_compile_definitions(suborno_tsf_unregister_failure_test PRIVATE
    UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
  )
  if(MSVC)
    target_compile_options(suborno_tsf_unregister_failure_test PRIVATE
      /W4 /WX /utf-8 /permissive-
    )
  endif()

  # Native Restart Manager helper: closes TSF DLL users before uninstall so
  # every installed file can be deleted immediately without a reboot.
  add_executable(SubornoTsfCleanup
    src/installer/SubornoTsfCleanup.cpp
  )
  target_link_libraries(SubornoTsfCleanup PRIVATE rstrtmgr user32)
  target_compile_definitions(SubornoTsfCleanup PRIVATE
    UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
  )
  if(MSVC)
    target_compile_options(SubornoTsfCleanup PRIVATE /W4 /WX /utf-8 /permissive-)
  endif()

  # CI-only visible-window process used to prove that uninstall closes a TSF DLL
  # holder gracefully instead of relying on a pending-delete-at-restart queue.
  add_executable(suborno_tsf_dll_lock_holder WIN32
    tests/windows_tsf_dll_lock_holder.cpp
  )
  target_link_libraries(suborno_tsf_dll_lock_holder PRIVATE user32 shell32)
  target_compile_definitions(suborno_tsf_dll_lock_holder PRIVATE
    UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00
  )
  if(MSVC)
    target_compile_options(suborno_tsf_dll_lock_holder PRIVATE /W4 /WX /utf-8 /permissive-)
  endif()

  add_executable(Suborno WIN32
    src/app/main.cpp
    src/tsf/ProfileActivation.cpp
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
