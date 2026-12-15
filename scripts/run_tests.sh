#!/usr/bin/env bash
set -euo pipefail

mkdir -p build/tests
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror \
  -DSUBORNO_ASSETS_DIR=\"$(pwd)/resources\" \
  -Iengine/include \
  -Iengine/include/suborno/engine \
  engine/src/Unicode.cpp \
  engine/src/Dictionary.cpp \
  engine/src/BornoPhonetic.cpp \
  engine/src/AvroPhonetic.cpp \
  engine/src/KhiproEngine.cpp \
  engine/src/FixedLayouts.cpp \
  engine/src/ImeEngine.cpp \
  tests/test_main.cpp \
  tests/test_unicode.cpp \
  tests/test_borno_phonetic.cpp \
  tests/test_avro_phonetic.cpp \
  tests/test_khipro.cpp \
  tests/test_fixed_layouts.cpp \
  tests/test_ime_engine.cpp \
  tests/test_golden_corpus.cpp \
  -o build/tests/suborno_tests

./build/tests/suborno_tests
