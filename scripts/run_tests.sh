#!/usr/bin/env bash
set -euo pipefail

mkdir -p build/linux
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror \
  -DSUBORNO_ASSETS_DIR=\"$(pwd)/assets\" \
  -Isrc \
  src/engine/Unicode.cpp \
  src/engine/Dictionary.cpp \
  src/engine/BornoPhonetic.cpp \
  src/engine/AvroPhonetic.cpp \
  src/engine/KhiproEngine.cpp \
  src/engine/FixedLayouts.cpp \
  src/engine/ImeEngine.cpp \
  tests/test_main.cpp \
  tests/test_unicode.cpp \
  tests/test_borno_phonetic.cpp \
  tests/test_avro_phonetic.cpp \
  tests/test_khipro.cpp \
  tests/test_fixed_layouts.cpp \
  tests/test_ime_engine.cpp \
  tests/test_dictionary.cpp \
  tests/test_golden_corpus.cpp \
  -o build/linux/suborno_tests

./build/linux/suborno_tests
