#pragma once

#include <chrono>
#include <cstddef>

namespace suborno::infrastructure {
class PerformanceMonitor {
public:
  using Clock = std::chrono::steady_clock;
  void Start() noexcept {
    start_ = Clock::now();
  }
  double ElapsedMilliseconds() const noexcept;

private:
  Clock::time_point start_ = Clock::now();
};
} // namespace suborno::infrastructure
