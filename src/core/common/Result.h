#pragma once

#include "Error.h"

#include <utility>

namespace suborno::core {

template <typename T> class Result {
public:
  Result(T value) : value_(std::move(value)), error_{} {}
  Result(Error error) : value_{}, error_(std::move(error)) {}

  bool IsOk() const noexcept {
    return !error_.code || error_.code == ErrorCode::None;
  }
  explicit operator bool() const noexcept {
    return IsOk();
  }
  T &Value() noexcept {
    return value_;
  }
  const T &Value() const noexcept {
    return value_;
  }
  const Error &GetError() const noexcept {
    return error_;
  }

private:
  T value_{};
  Error error_;
};

} // namespace suborno::core