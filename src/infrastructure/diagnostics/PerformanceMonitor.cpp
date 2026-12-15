#include "PerformanceMonitor.h"

namespace suborno::infrastructure {
double PerformanceMonitor::ElapsedMilliseconds() const noexcept {
  return std::chrono::duration<double, std::milli>(Clock::now() - start_).count();
}
} // namespace suborno::infrastructure
