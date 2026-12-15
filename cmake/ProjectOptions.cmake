option(SUBORNO_ENABLE_SANITIZERS
  "Enable AddressSanitizer and UndefinedBehaviorSanitizer for supported targets"
  OFF
)
option(SUBORNO_ENABLE_COVERAGE
  "Enable gcov-compatible coverage instrumentation for supported targets"
  OFF
)
option(SUBORNO_BUILD_FUZZERS
  "Build Clang libFuzzer smoke target for portable engine input paths"
  OFF
)

if((SUBORNO_ENABLE_SANITIZERS OR SUBORNO_ENABLE_COVERAGE) AND
   NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  message(FATAL_ERROR "Sanitizers and coverage instrumentation require GCC or Clang.")
endif()

if(SUBORNO_BUILD_FUZZERS AND
   (NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR WIN32))
  message(FATAL_ERROR "SUBORNO_BUILD_FUZZERS requires the Clang compiler on a non-Windows host.")
endif()

if(SUBORNO_BUILD_FUZZERS AND NOT BUILD_TESTING)
  message(FATAL_ERROR "SUBORNO_BUILD_FUZZERS requires BUILD_TESTING=ON.")
endif()

function(suborno_configure_cpp_target target_name)
  target_compile_features(${target_name} PRIVATE cxx_std_23)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /WX /utf-8 /permissive-)
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
endfunction()

function(suborno_enable_sanitizers target_name)
  if(SUBORNO_ENABLE_SANITIZERS)
    get_target_property(target_type ${target_name} TYPE)
    target_compile_options(${target_name} PRIVATE
      -fsanitize=address,undefined
      -fno-omit-frame-pointer
    )
    if(NOT target_type STREQUAL "STATIC_LIBRARY")
      target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
endfunction()

function(suborno_enable_coverage target_name)
  if(SUBORNO_ENABLE_COVERAGE)
    get_target_property(target_type ${target_name} TYPE)
    target_compile_options(${target_name} PRIVATE --coverage -O0 -g)
    if(NOT target_type STREQUAL "STATIC_LIBRARY")
      target_link_options(${target_name} PRIVATE --coverage)
    endif()
  endif()
endfunction()
