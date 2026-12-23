// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_PLATFORM_WINDOWS_COM_COM_PTR_H
#define SUBORNO_PLATFORM_WINDOWS_COM_COM_PTR_H

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#ifdef _WIN32
#include <unknwn.h>
#endif

namespace suborno::com {

// Minimal owning smart pointer for COM interface pointers.
//
// This is deliberately not WRL and adds no dependency: it only requires T to
// provide the usual COM AddRef()/Release()/QueryInterface() members, none of
// which may throw (the COM contract). Because it never includes Windows
// headers unconditionally, the ownership logic can be unit-tested on Linux
// with a fake COM object; only the __uuidof convenience overload is
// Windows-only.
//
// Ownership rules, chosen so the classic manual-refcount mistakes cannot be
// expressed accidentally:
//   * ComPtr(T*) and reset(T*) take a *borrowed* pointer and AddRef it.
//   * attach(T*) and adopt(T*) take over an already-owned reference (for
//     example a fresh `new` object or an out-parameter result) and do not
//     AddRef. Every adopted reference is Released exactly once.
//   * Copying AddRefs; moving transfers without touching the refcount and
//     leaves the source null. Self-copy, self-move, reset(get()) and
//     self-attach are all safe no-ops net of refcount.
//   * put() Releases any current pointer before handing out T** for an
//     out-parameter, so reusing a ComPtr as an out-parameter cannot leak the
//     previous interface. Do not call put() through the very pointer being
//     replaced (p.get()->Method(p.put())), as that Release may destroy the
//     callee first.
//   * There is no implicit conversion to T* and operator& is deleted, so a
//     ComPtr cannot silently decay into a raw pointer that someone Releases
//     a second time. Use get() for borrowed access and detach() to hand the
//     owned reference to a caller.
template <typename T> class ComPtr {
public:
  using Interface = T;

  ComPtr() noexcept = default;
  explicit ComPtr(std::nullptr_t) noexcept {}

  // Borrowed pointer: AddRefs.
  explicit ComPtr(T *ptr) noexcept : ptr_(ptr) {
    AddRefIfNeeded();
  }

  ComPtr(const ComPtr &other) noexcept : ptr_(other.ptr_) {
    AddRefIfNeeded();
  }

  template <typename U>
    requires std::is_convertible_v<U *, T *>
  explicit ComPtr(const ComPtr<U> &other) noexcept : ptr_(other.get()) {
    AddRefIfNeeded();
  }

  ComPtr(ComPtr &&other) noexcept : ptr_(other.detach()) {}

  template <typename U>
    requires std::is_convertible_v<U *, T *>
  explicit ComPtr(ComPtr<U> &&other) noexcept : ptr_(std::move(other).detach()) {}

  ~ComPtr() {
    ReleaseIfNeeded();
  }

  ComPtr &operator=(const ComPtr &other) noexcept {
    if (this == std::addressof(other)) {
      return *this;
    }
    // Copy-then-swap AddRefs the new pointer before Releasing the old one,
    // so assignment between two ComPtrs holding the same interface is safe.
    ComPtr copy(other);
    swap(copy);
    return *this;
  }

  template <typename U>
    requires std::is_convertible_v<U *, T *>
  ComPtr &operator=(const ComPtr<U> &other) noexcept {
    ComPtr copy(other);
    swap(copy);
    return *this;
  }

  ComPtr &operator=(ComPtr &&other) noexcept {
    if (this != std::addressof(other)) {
      reset();
      ptr_ = other.detach();
    }
    return *this;
  }

  template <typename U>
    requires std::is_convertible_v<U *, T *>
  ComPtr &operator=(ComPtr<U> &&other) noexcept {
    reset();
    ptr_ = std::move(other).detach();
    return *this;
  }

  ComPtr &operator=(std::nullptr_t) noexcept {
    reset();
    return *this;
  }

  // Takes over an already-owned reference without AddRef.
  static ComPtr adopt(T *ptr) noexcept {
    ComPtr result;
    result.attach(ptr);
    return result;
  }

  [[nodiscard]] T *get() const noexcept {
    return ptr_;
  }

  T *operator->() const noexcept {
    return ptr_;
  }

  T &operator*() const noexcept {
    return *ptr_;
  }

  explicit operator bool() const noexcept {
    return ptr_ != nullptr;
  }

  // Releases the owned reference, if any. The member is nulled before
  // Release() runs, so re-entrant access during destruction sees an empty
  // ComPtr rather than a dangling pointer.
  void reset() noexcept {
    T *old = ptr_;
    ptr_ = nullptr;
    if (old != nullptr) {
      old->Release();
    }
  }

  // Borrowed pointer: AddRefs the new pointer before Releasing the old one,
  // so reset(get()) leaves the refcount unchanged.
  void reset(T *ptr) noexcept {
    if (ptr != nullptr) {
      ptr->AddRef();
    }
    reset();
    ptr_ = ptr;
  }

  // Takes over an already-owned reference without AddRef, Releasing any
  // pointer currently held. Attaching the pointer already held is a no-op:
  // the reference it represents is already the owned one.
  void attach(T *ptr) noexcept {
    if (ptr_ == ptr) {
      return;
    }
    reset();
    ptr_ = ptr;
  }

  // Hands the owned reference to the caller without Releasing it.
  T *detach() noexcept {
    T *ptr = ptr_;
    ptr_ = nullptr;
    return ptr;
  }

  // Out-parameter access: Releases the current pointer first, so the callee
  // writing through the returned T** cannot leak the previous interface.
  T **put() noexcept {
    reset();
    return &ptr_;
  }

  void swap(ComPtr &other) noexcept {
    std::swap(ptr_, other.ptr_);
  }

  // QueryInterface into another ComPtr. The destination is cleared first
  // (Releasing whatever it held, so reuse cannot leak), and a temporary
  // reference keeps the source object alive even when querying into *this.
  // On failure the destination stays null; a callee that wrongly returns a
  // pointer together with a failure code has that pointer Released rather
  // than leaked. Querying an empty ComPtr returns E_POINTER.
  template <typename U, typename Iid>
  auto QueryInterface(const Iid &iid, ComPtr<U> &out) const noexcept
      -> decltype(std::declval<T &>().QueryInterface(iid, std::declval<void **>())) {
    using Result = decltype(std::declval<T &>().QueryInterface(iid, std::declval<void **>()));
    const ComPtr keepAlive(*this);
    out.reset();
    if (keepAlive.ptr_ == nullptr) {
      return static_cast<Result>(static_cast<std::int32_t>(0x80004003U)); // E_POINTER
    }
    U *raw = nullptr;
    const Result result = keepAlive.ptr_->QueryInterface(iid, reinterpret_cast<void **>(&raw));
    if (static_cast<std::int32_t>(result) >= 0 && raw != nullptr) {
      out.attach(raw);
    } else if (raw != nullptr) {
      raw->Release();
    }
    return result;
  }

#ifdef _WIN32
  template <typename U> HRESULT QueryInterface(ComPtr<U> &out) const noexcept {
    return QueryInterface(__uuidof(U), out);
  }
#endif

  ComPtr *operator&() = delete;
  const ComPtr *operator&() const = delete;

private:
  void AddRefIfNeeded() noexcept {
    if (ptr_ != nullptr) {
      ptr_->AddRef();
    }
  }

  void ReleaseIfNeeded() noexcept {
    reset();
  }

  T *ptr_ = nullptr;
};

template <typename T> void swap(ComPtr<T> &left, ComPtr<T> &right) noexcept {
  left.swap(right);
}

template <typename T, typename U>
bool operator==(const ComPtr<T> &left, const ComPtr<U> &right) noexcept {
  return left.get() == right.get();
}

template <typename T, typename U>
bool operator!=(const ComPtr<T> &left, const ComPtr<U> &right) noexcept {
  return left.get() != right.get();
}

// Comparing against nullptr is the one operation that is always meaningful
// on a moved-from ComPtr, which is defined to be empty; the analyzer's
// use-after-move warning is therefore suppressed for these four operators.
template <typename T> bool operator==(const ComPtr<T> &ptr, std::nullptr_t) noexcept {
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
  return ptr.get() == nullptr;
}

template <typename T> bool operator==(std::nullptr_t, const ComPtr<T> &ptr) noexcept {
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
  return ptr.get() == nullptr;
}

template <typename T> bool operator!=(const ComPtr<T> &ptr, std::nullptr_t) noexcept {
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
  return ptr.get() != nullptr;
}

template <typename T> bool operator!=(std::nullptr_t, const ComPtr<T> &ptr) noexcept {
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
  return ptr.get() != nullptr;
}

} // namespace suborno::com

#endif // SUBORNO_PLATFORM_WINDOWS_COM_COM_PTR_H
