#include "Logger.h"

namespace suborno::infrastructure {
void Logger::Add(std::string message) {
  contents_.append(message).push_back('\n');
}
} // namespace suborno::infrastructure
