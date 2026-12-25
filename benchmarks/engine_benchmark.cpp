// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors

#include "ImeEngine.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

namespace {

constexpr std::uint64_t kWarmupIterations = 5'000;
constexpr std::uint64_t kMeasuredIterations = 100'000;

template <typename Operation> void Measure(std::string_view name, Operation &&operation) {
  std::uint64_t checksum = 0;
  for (std::uint64_t i = 0; i < kWarmupIterations; ++i) {
    checksum += operation().size();
  }

  const auto start = std::chrono::steady_clock::now();
  for (std::uint64_t i = 0; i < kMeasuredIterations; ++i) {
    checksum += operation().size();
  }
  const auto elapsed = std::chrono::steady_clock::now() - start;
  const auto seconds = std::chrono::duration<double>(elapsed).count();

  std::cout << name << ": " << (kMeasuredIterations / seconds) << " ops/s, "
            << (seconds * 1'000'000'000.0 / kMeasuredIterations) << " ns/op (checksum " << checksum
            << ")\n";
}

} // namespace

int main() {
  suborno::engine::ImeEngine engine;
  auto settings = engine.GetSettings();

  settings.currentLayout = suborno::engine::LayoutId::BornoPhonetic;
  engine.SetSettings(settings);
  Measure("Borno phonetic conversion", [&engine] { return engine.ConvertString("bangladesh"); });

  settings.currentLayout = suborno::engine::LayoutId::AvroPhonetic;
  engine.SetSettings(settings);
  Measure("Avro phonetic conversion", [&engine] { return engine.ConvertString("bangladesh"); });
}
