add_library(suborno_engine STATIC
  unicode/Unicode.cpp
  unicode/Normalization.cpp
  unicode/GraphemeProcessor.cpp
  phonetic/Dictionary.cpp
  phonetic/BornoPhonetic.cpp
  phonetic/AvroPhonetic.cpp
  phonetic/KhiproEngine.cpp
  phonetic/ImeEngine.cpp
  layouts/FixedLayouts.cpp
  composition/CompositionEngine.cpp
  composition/CompositionProcessor.cpp
  keyboard/KeyboardEngine.cpp
  keyboard/KeyboardMapper.cpp
  bengali/BengaliProcessor.cpp
  layouts/LayoutEngine.cpp
  layouts/LayoutLoader.cpp
  conversion/TextConverter.cpp
  conversion/EncodingConverter.cpp
)

target_include_directories(suborno_engine
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/phonetic"
    "${CMAKE_CURRENT_SOURCE_DIR}/unicode"
    "${CMAKE_CURRENT_SOURCE_DIR}/layouts"
    "${CMAKE_CURRENT_SOURCE_DIR}/composition"
    "${CMAKE_CURRENT_SOURCE_DIR}/keyboard"
    "${CMAKE_CURRENT_SOURCE_DIR}/bengali"
    "${CMAKE_CURRENT_SOURCE_DIR}/conversion"
)

target_compile_features(suborno_engine PUBLIC cxx_std_23)

if(MSVC)
  target_compile_options(suborno_engine PRIVATE /W4 /WX /utf-8 /permissive-)
  target_compile_definitions(suborno_engine PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(suborno_engine PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
