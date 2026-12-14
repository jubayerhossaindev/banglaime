if(NOT WIN32)
  return()
endif()

add_library(suborno_tsf_support INTERFACE)
target_include_directories(suborno_tsf_support INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/src/core"
  "${CMAKE_SOURCE_DIR}/src/core/common"
  "${CMAKE_SOURCE_DIR}/src/core/phonetic"
)
