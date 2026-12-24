// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "com/ComBoundary.h"
#include "test_framework.h"

#include <cstdint>
#include <exception>
#include <limits>
#include <new>
#include <stdexcept>

namespace {

using suborno::com::AdvanceEnumeratorPosition;
using suborno::com::InvokeComBoundary;
using suborno::com::kComFail;
using suborno::com::kComOutOfMemory;

constexpr std::int32_t kOk = 0;
constexpr std::uint32_t kTotal = 2; // The display-attribute enumerator's size.

} // namespace

SUBORNO_TEST(ComBoundary, PassesThroughResult) {
  EXPECT_EQ(InvokeComBoundary([] { return kOk; }), kOk);
  EXPECT_EQ(InvokeComBoundary([] { return kComFail; }), kComFail);
}

SUBORNO_TEST(ComBoundary, BadAllocBecomesOutOfMemory) {
  const std::int32_t result = InvokeComBoundary([] -> std::int32_t { throw std::bad_alloc{}; });
  EXPECT_EQ(result, kComOutOfMemory);
}

SUBORNO_TEST(ComBoundary, BadArrayNewLengthBecomesOutOfMemory) {
  const std::int32_t result =
      InvokeComBoundary([] -> std::int32_t { throw std::bad_array_new_length{}; });
  EXPECT_EQ(result, kComOutOfMemory);
}

SUBORNO_TEST(ComBoundary, LengthErrorBecomesOutOfMemory) {
  const std::int32_t result =
      InvokeComBoundary([] -> std::int32_t { throw std::length_error{"too long"}; });
  EXPECT_EQ(result, kComOutOfMemory);
}

SUBORNO_TEST(ComBoundary, OtherExceptionsBecomeFail) {
  const std::int32_t result =
      InvokeComBoundary([] -> std::int32_t { throw std::runtime_error{"boom"}; });
  EXPECT_EQ(result, kComFail);
}

SUBORNO_TEST(ComBoundary, NonStandardExceptionsBecomeFail) {
  // Rethrow a non-std::exception payload through exception_ptr: the
  // boundary must still convert it via catch (...), exactly as it
  // would a foreign exception escaping a COM method body.
  const std::int32_t result = InvokeComBoundary(
      [] -> std::int32_t { std::rethrow_exception(std::make_exception_ptr(42)); });
  EXPECT_EQ(result, kComFail);
}

SUBORNO_TEST(ComBoundary, VoidCallbackSwallowsExceptions) {
  bool ran = false;
  InvokeComBoundary([&ran] {
    ran = true;
    throw std::bad_alloc{};
  });
  EXPECT_TRUE(ran);
}

SUBORNO_TEST(EnumSkip, SkipsWithinSequence) {
  const auto result = AdvanceEnumeratorPosition(0, 1, kTotal);
  EXPECT_EQ(result.position, 1U);
  EXPECT_TRUE(result.skippedAll);
}

SUBORNO_TEST(EnumSkip, ExactSkipToEndIsAllSkipped) {
  // Landing exactly on the end after skipping the full requested count is
  // S_OK, not S_FALSE: the sequence only "runs out" when fewer than the
  // requested number of elements remain.
  const auto result = AdvanceEnumeratorPosition(1, 1, kTotal);
  EXPECT_EQ(result.position, kTotal);
  EXPECT_TRUE(result.skippedAll);
}

SUBORNO_TEST(EnumSkip, SkipZeroAtEndIsAllSkipped) {
  const auto result = AdvanceEnumeratorPosition(kTotal, 0, kTotal);
  EXPECT_EQ(result.position, kTotal);
  EXPECT_TRUE(result.skippedAll);
}

SUBORNO_TEST(EnumSkip, SkipPastEndClampsAndReportsShort) {
  const auto result = AdvanceEnumeratorPosition(0, 3, kTotal);
  EXPECT_EQ(result.position, kTotal);
  EXPECT_FALSE(result.skippedAll);
}

SUBORNO_TEST(EnumSkip, HugeCountDoesNotWrapAround) {
  // Regression: position += count overflowed ULONG for counts near
  // UINT32_MAX, wrapping back inside the sequence so Next() repeated
  // elements instead of reporting the sequence exhausted.
  constexpr std::uint32_t kHuge = std::numeric_limits<std::uint32_t>::max();
  const auto fromStart = AdvanceEnumeratorPosition(0, kHuge, kTotal);
  EXPECT_EQ(fromStart.position, kTotal);
  EXPECT_FALSE(fromStart.skippedAll);

  const auto fromMiddle = AdvanceEnumeratorPosition(1, kHuge, kTotal);
  EXPECT_EQ(fromMiddle.position, kTotal);
  EXPECT_FALSE(fromMiddle.skippedAll);

  const auto fromEnd = AdvanceEnumeratorPosition(kTotal, kHuge, kTotal);
  EXPECT_EQ(fromEnd.position, kTotal);
  EXPECT_FALSE(fromEnd.skippedAll);
}

SUBORNO_TEST(EnumSkip, PositionBeyondTotalClamps) {
  const auto result = AdvanceEnumeratorPosition(kTotal + 5, 1, kTotal);
  EXPECT_EQ(result.position, kTotal);
  EXPECT_FALSE(result.skippedAll);
}
