# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Suborno IME Authors

add_executable(suborno_engine_benchmark engine_benchmark.cpp)
target_link_libraries(suborno_engine_benchmark PRIVATE suborno_engine)
target_compile_features(suborno_engine_benchmark PRIVATE cxx_std_23)
suborno_configure_cpp_target(suborno_engine_benchmark)
# Sanitizers are opt-in; when enabled the benchmark links the instrumented
# engine, so instrument it too (its timings are then overhead, not signal).
suborno_enable_sanitizers(suborno_engine_benchmark)

add_executable(suborno_unicode_benchmark unicode_benchmark.cpp)
target_link_libraries(suborno_unicode_benchmark PRIVATE suborno_engine)
target_compile_features(suborno_unicode_benchmark PRIVATE cxx_std_23)
suborno_configure_cpp_target(suborno_unicode_benchmark)
suborno_enable_sanitizers(suborno_unicode_benchmark)
