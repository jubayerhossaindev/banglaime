#pragma once

#include <string>

namespace suborno::core {

enum class ErrorCode {
  None,
  InvalidArgument,
  NotFound,
  IoError,
  ParseError,
  Unsupported,
};

struct Error {
  ErrorCode code = ErrorCode::None;
  std::string message;

  explicit operator bool() const noexcept {
    return code != ErrorCode::None;
  }
};

} // namespace suborno::core