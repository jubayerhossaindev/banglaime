// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "com/ComPtr.h"
#include "test_framework.h"

#include <utility>

namespace {

using suborno::com::ComPtr;

constexpr long kOk = 0;
constexpr long kNoInterface = static_cast<long>(static_cast<int>(0x80004002U)); // E_NOINTERFACE
constexpr long kPointer = static_cast<long>(static_cast<int>(0x80004003U));     // E_POINTER
constexpr int kIidUnknown = 1;
constexpr int kIidDerived = 2;

// Refcount state lives outside the fake object so tests can inspect it after
// the final Release, which marks the object destroyed instead of deleting
// the stack-allocated fake.
struct FakeState {
  int refCount = 0;
  int addRefCalls = 0;
  int releaseCalls = 0;
  bool destroyed = false;
};

class FakeUnknown {
public:
  explicit FakeUnknown(FakeState &state) noexcept : state_(state) {
    // A freshly created COM object starts with one owned reference.
    state_.refCount = 1;
  }

  FakeUnknown(const FakeUnknown &) = delete;
  FakeUnknown &operator=(const FakeUnknown &) = delete;
  virtual ~FakeUnknown() = default;

  unsigned long AddRef() noexcept {
    ++state_.addRefCalls;
    return static_cast<unsigned long>(++state_.refCount);
  }

  unsigned long Release() noexcept {
    ++state_.releaseCalls;
    const int remaining = --state_.refCount;
    if (remaining == 0) {
      state_.destroyed = true;
    }
    return static_cast<unsigned long>(remaining);
  }

  long QueryInterface(const int &iid, void **object) noexcept {
    if (object == nullptr) {
      return kPointer;
    }
    *object = nullptr;
    if (iid == kIidUnknown) {
      *object = static_cast<FakeUnknown *>(this);
      AddRef();
      return kOk;
    }
    if (iid == kIidDerived && derived_ != nullptr) {
      *object = derived_;
      AddRef();
      return kOk;
    }
    return kNoInterface;
  }

  // Set by tests whose fake also implements the derived interface.
  void SetDerived(void *derived) noexcept {
    derived_ = derived;
  }

private:
  FakeState &state_;
  void *derived_ = nullptr;
};

class FakeDerived : public FakeUnknown {
public:
  using FakeUnknown::FakeUnknown;
};

} // namespace

SUBORNO_TEST(ComPtr, AdoptReleasesExactlyOnceAtScopeExit) {
  FakeState state;
  FakeUnknown fake(state);
  {
    const ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
    EXPECT_TRUE(ptr);
    EXPECT_TRUE(ptr.get() == &fake);
    EXPECT_EQ(state.refCount, 1);
    EXPECT_EQ(state.addRefCalls, 0);
  }
  EXPECT_EQ(state.refCount, 0);
  EXPECT_EQ(state.releaseCalls, 1);
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, BorrowedConstructorAddRefs) {
  FakeState state;
  FakeUnknown fake(state);
  {
    const ComPtr<FakeUnknown> ptr(&fake);
    EXPECT_EQ(state.refCount, 2);
    EXPECT_EQ(state.addRefCalls, 1);
  }
  EXPECT_EQ(state.refCount, 1);
  EXPECT_FALSE(state.destroyed);
  fake.Release();
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, CopyAddRefsAndSelfAssignmentIsSafe) {
  FakeState state;
  FakeUnknown fake(state);
  {
    ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
    const ComPtr<FakeUnknown> copy = ptr;
    EXPECT_EQ(state.refCount, 2);
    ComPtr<FakeUnknown> assigned;
    assigned = ptr;
    EXPECT_EQ(state.refCount, 3);
    const ComPtr<FakeUnknown> &alias = ptr;
    ptr = alias;
    EXPECT_EQ(state.refCount, 3);
    EXPECT_FALSE(state.destroyed);
  }
  EXPECT_EQ(state.refCount, 0);
  EXPECT_EQ(state.releaseCalls, 3);
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, MoveTransfersWithoutRefcountChange) {
  FakeState state;
  FakeUnknown fake(state);
  {
    ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
    ComPtr<FakeUnknown> moved = std::move(ptr);
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
    EXPECT_TRUE(ptr == nullptr);
    EXPECT_TRUE(moved.get() == &fake);
    EXPECT_EQ(state.refCount, 1);
    EXPECT_EQ(state.addRefCalls, 0);
    EXPECT_EQ(state.releaseCalls, 0);

    ComPtr<FakeUnknown> assigned;
    assigned = std::move(moved);
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
    EXPECT_TRUE(moved == nullptr);
    EXPECT_EQ(state.refCount, 1);

    ComPtr<FakeUnknown> &alias = assigned;
    assigned = std::move(alias);
    EXPECT_TRUE(assigned.get() == &fake);
    EXPECT_EQ(state.refCount, 1);
    EXPECT_FALSE(state.destroyed);
  }
  EXPECT_EQ(state.refCount, 0);
  EXPECT_EQ(state.releaseCalls, 1);
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, ConvertingCopyAndMoveFromDerivedToBase) {
  FakeState state;
  FakeDerived fake(state);
  {
    ComPtr<FakeDerived> derived = ComPtr<FakeDerived>::adopt(&fake);
    const ComPtr<FakeUnknown> copied(derived);
    EXPECT_EQ(state.refCount, 2);
    const ComPtr<FakeUnknown> moved(std::move(derived));
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
    EXPECT_TRUE(derived == nullptr);
    EXPECT_EQ(state.refCount, 2);
    EXPECT_TRUE(copied.get() == moved.get());
  }
  EXPECT_EQ(state.refCount, 0);
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, ResetReleasesAndResetSamePointerIsSafe) {
  FakeState state;
  FakeUnknown fake(state);
  ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
  ptr.reset(ptr.get());
  EXPECT_EQ(state.refCount, 1);
  EXPECT_FALSE(state.destroyed);
  ptr.reset();
  EXPECT_TRUE(ptr == nullptr);
  EXPECT_EQ(state.refCount, 0);
  EXPECT_TRUE(state.destroyed);
  // Resetting an empty ComPtr must not Release again.
  ptr.reset();
  ptr = nullptr;
  EXPECT_EQ(state.releaseCalls, 2);
}

SUBORNO_TEST(ComPtr, AttachTakesOwnershipAndReleasesPrevious) {
  FakeState firstState;
  FakeUnknown first(firstState);
  FakeState secondState;
  FakeUnknown second(secondState);
  {
    ComPtr<FakeUnknown> ptr;
    ptr.attach(&first);
    EXPECT_EQ(firstState.refCount, 1);
    EXPECT_EQ(firstState.addRefCalls, 0);
    ptr.attach(ptr.get());
    EXPECT_EQ(firstState.refCount, 1);
    EXPECT_FALSE(firstState.destroyed);
    ptr.attach(&second);
    EXPECT_TRUE(firstState.destroyed);
    EXPECT_EQ(secondState.refCount, 1);
  }
  EXPECT_TRUE(secondState.destroyed);
  EXPECT_EQ(secondState.releaseCalls, 1);
}

SUBORNO_TEST(ComPtr, DetachHandsOverReferenceWithoutRelease) {
  FakeState state;
  FakeUnknown fake(state);
  FakeUnknown *raw = nullptr;
  {
    ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
    raw = ptr.detach();
    EXPECT_TRUE(ptr == nullptr);
  }
  EXPECT_TRUE(raw == &fake);
  EXPECT_EQ(state.refCount, 1);
  EXPECT_EQ(state.releaseCalls, 0);
  raw->Release();
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, PutReleasesPreviousBeforeOutParameterWrite) {
  FakeState firstState;
  FakeUnknown first(firstState);
  FakeState secondState;
  FakeUnknown second(secondState);
  {
    ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&first);
    // Simulate a callee writing an already-owned reference through T**.
    *ptr.put() = &second;
    EXPECT_TRUE(firstState.destroyed);
    EXPECT_TRUE(ptr.get() == &second);
    EXPECT_EQ(secondState.refCount, 1);
  }
  EXPECT_TRUE(secondState.destroyed);
  EXPECT_EQ(secondState.releaseCalls, 1);
}

SUBORNO_TEST(ComPtr, QueryInterfaceSuccessAddRefsAndClearsDestination) {
  FakeState state;
  FakeDerived fake(state);
  fake.SetDerived(&fake);
  FakeState previousState;
  FakeUnknown previous(previousState);
  {
    const ComPtr<FakeUnknown> source = ComPtr<FakeUnknown>::adopt(&fake);
    ComPtr<FakeDerived> derived;
    ComPtr<FakeUnknown> destination = ComPtr<FakeUnknown>::adopt(&previous);
    const long result = source.QueryInterface(kIidUnknown, destination);
    EXPECT_EQ(result, kOk);
    EXPECT_TRUE(destination.get() == static_cast<FakeUnknown *>(&fake));
    EXPECT_EQ(state.refCount, 2);
    // The destination's previous interface was Released, not leaked.
    EXPECT_TRUE(previousState.destroyed);

    const long derivedResult = source.QueryInterface(kIidDerived, derived);
    EXPECT_EQ(derivedResult, kOk);
    EXPECT_TRUE(derived.get() == &fake);
    EXPECT_EQ(state.refCount, 3);
  }
  EXPECT_EQ(state.refCount, 0);
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, QueryInterfaceFailureClearsDestination) {
  FakeState state;
  FakeUnknown fake(state);
  FakeState previousState;
  FakeUnknown previous(previousState);
  {
    const ComPtr<FakeUnknown> source = ComPtr<FakeUnknown>::adopt(&fake);
    ComPtr<FakeUnknown> destination = ComPtr<FakeUnknown>::adopt(&previous);
    const long result = source.QueryInterface(99, destination);
    EXPECT_EQ(result, kNoInterface);
    EXPECT_TRUE(destination == nullptr);
    EXPECT_TRUE(previousState.destroyed);
    EXPECT_EQ(state.refCount, 1);
  }
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, QueryInterfaceOnEmptyReturnsPointerError) {
  FakeState previousState;
  FakeUnknown previous(previousState);
  const ComPtr<FakeUnknown> empty;
  ComPtr<FakeUnknown> destination = ComPtr<FakeUnknown>::adopt(&previous);
  const long result = empty.QueryInterface(kIidUnknown, destination);
  EXPECT_EQ(result, kPointer);
  EXPECT_TRUE(destination == nullptr);
  EXPECT_TRUE(previousState.destroyed);
}

SUBORNO_TEST(ComPtr, QueryInterfaceIntoSelfKeepsSoleReferenceAlive) {
  FakeState state;
  FakeUnknown fake(state);
  {
    ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
    const long result = ptr.QueryInterface(kIidUnknown, ptr);
    EXPECT_EQ(result, kOk);
    EXPECT_TRUE(ptr.get() == &fake);
    EXPECT_EQ(state.refCount, 1);
    EXPECT_FALSE(state.destroyed);
  }
  EXPECT_EQ(state.refCount, 0);
  EXPECT_TRUE(state.destroyed);
}

SUBORNO_TEST(ComPtr, SwapAndNullptrComparisons) {
  FakeState state;
  FakeUnknown fake(state);
  ComPtr<FakeUnknown> empty;
  EXPECT_TRUE(empty == nullptr);
  EXPECT_TRUE(nullptr == empty);
  EXPECT_FALSE(empty != nullptr);
  {
    ComPtr<FakeUnknown> ptr = ComPtr<FakeUnknown>::adopt(&fake);
    EXPECT_TRUE(ptr != nullptr);
    EXPECT_TRUE(nullptr != ptr);
    ptr.swap(empty);
    EXPECT_TRUE(ptr == nullptr);
    EXPECT_TRUE(empty.get() == &fake);
    EXPECT_EQ(state.refCount, 1);
  }
  EXPECT_FALSE(state.destroyed);
  empty.reset();
  EXPECT_TRUE(state.destroyed);
}
