#!/usr/bin/env bash
# Build and run the portable C++23 engine test suite via the canonical
# CMake presets (see CMakePresets.json / docs/BUILDING.md).
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

cmake --preset linux-tests-release
cmake --build --preset linux-tests-release --parallel
ctest --preset linux-tests-release --output-on-failure
