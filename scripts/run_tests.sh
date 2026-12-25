#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${SUBORNO_TEST_BUILD_DIR:-${repo_root}/build/linux-strict-gcc}"
parallelism="${CMAKE_BUILD_PARALLEL_LEVEL:-2}"

command -v cmake >/dev/null 2>&1 || {
  printf '%s\n' "[ERROR] CMake 3.25+ is required." >&2
  exit 127
}
command -v ninja >/dev/null 2>&1 || {
  printf '%s\n' "[ERROR] Ninja is required." >&2
  exit 127
}
command -v g++ >/dev/null 2>&1 || {
  printf '%s\n' "[ERROR] A C++23-capable GCC compiler (g++) is required." >&2
  exit 127
}

printf '%s\n' "[INFO] Configuring the canonical CMake project with GCC and project -Werror settings."
cmake --fresh -S "${repo_root}" -B "${build_dir}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++

cmake --build "${build_dir}" --parallel "${parallelism}"
ctest --test-dir "${build_dir}" --output-on-failure --verbose

printf '%s\n' "[PASS] Strict GCC C++23 build and complete CTest suite."
