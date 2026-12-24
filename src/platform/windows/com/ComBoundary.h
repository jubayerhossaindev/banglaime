// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_PLATFORM_WINDOWS_COM_COM_BOUNDARY_H
#define SUBORNO_PLATFORM_WINDOWS_COM_COM_BOUNDARY_H

#include <cstdint>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace suborno::com {

// COM contract helpers shared by every interface Suborno hands to Windows.
//
// A COM method must never let a C++ exception escape into the caller: the
// caller is the host application (Notepad, Chrome, Explorer, ...), which
// neither expects nor can unwind a foreign exception, so an escaping
// std::bad_alloc from a settings reload or an engine allocation would take
// the host process down with it. Every COM entry point that can reach
// throwing code therefore runs its body through InvokeComBoundary, which
// translates allocation failure to E_OUTOFMEMORY and anything else to
// E_FAIL. The HRESULT values are spelled as integers (the same trick
// ComPtr uses for E_POINTER) so this header stays free of Windows headers
// and the translation logic is unit-testable on Linux.

inline constexpr std::int32_t kComOutOfMemory =
    static_cast<std::int32_t>(0x8007000EU);                                      // E_OUTOFMEMORY
inline constexpr std::int32_t kComFail = static_cast<std::int32_t>(0x80004005U); // E_FAIL

// Runs fn() and returns its result, converting any exception into the
// matching failure code instead of letting it cross the COM boundary.
// fn must return an HRESULT-like integral type, or void for callbacks
// whose failure the caller cannot observe (the exception is swallowed).
template <typename F> auto InvokeComBoundary(F &&fn) noexcept -> std::invoke_result_t<F> {
  using Result = std::invoke_result_t<F>;
  try {
    if constexpr (std::is_void_v<Result>) {
      std::forward<F>(fn)();
    } else {
      return std::forward<F>(fn)();
    }
  } catch (const std::bad_alloc &) {
    // Also covers std::bad_array_new_length, which derives from bad_alloc.
    if constexpr (!std::is_void_v<Result>) {
      return static_cast<Result>(kComOutOfMemory);
    }
  } catch (const std::length_error &) {
    // A container refusing an impossible size is an allocation failure in
    // everything but name; reporting E_FAIL would hide the real cause.
    if constexpr (!std::is_void_v<Result>) {
      return static_cast<Result>(kComOutOfMemory);
    }
  } catch (...) {
    if constexpr (!std::is_void_v<Result>) {
      return static_cast<Result>(kComFail);
    }
  }
  // Reached only by the void instantiation (every non-void path above
  // returns); spelled out so the function's contract is visible to
  // readers and analysers that do not evaluate the if constexpr.
  if constexpr (!std::is_void_v<Result>) {
    return static_cast<Result>(kComFail);
  }
}

// Result of advancing a COM enumerator: where it landed, and whether the
// full requested count was skipped (S_OK) or the sequence ran out first
// (S_FALSE), per the IEnumXXX::Skip contract.
struct EnumSkipResult {
  std::uint32_t position;
  bool skippedAll;
};

// Saturating Skip arithmetic. The naive `position += count` wraps around
// for a hostile or buggy count near UINT32_MAX, landing the enumerator
// back inside the sequence so Next() hands out elements a second time.
// Here the position clamps at total and can never overflow: count is only
// ever added when it fits within the remaining elements.
constexpr EnumSkipResult AdvanceEnumeratorPosition(std::uint32_t position, std::uint32_t count,
                                                   std::uint32_t total) noexcept {
  const std::uint32_t clamped = position < total ? position : total;
  const std::uint32_t remaining = total - clamped;
  if (count <= remaining) {
    return {.position = clamped + count, .skippedAll = true};
  }
  return {.position = total, .skippedAll = false};
}

} // namespace suborno::com

#endif // SUBORNO_PLATFORM_WINDOWS_COM_COM_BOUNDARY_H
