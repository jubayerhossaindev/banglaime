# Windows platform integration is configured in the TSF subdirectory.
add_subdirectory(tsf)

# Native Restart Manager cleanup helper used by the installer and uninstaller.
if(WIN32)
  add_executable(SubornoTsfCleanup "${CMAKE_SOURCE_DIR}/src/installer/SubornoTsfCleanup.cpp")
  target_link_libraries(SubornoTsfCleanup PRIVATE rstrtmgr user32)
  target_compile_definitions(SubornoTsfCleanup PRIVATE UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
  set_target_properties(SubornoTsfCleanup PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  suborno_configure_cpp_target(SubornoTsfCleanup)
endif()
