// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include "Globals.h"
#include "Private.h"

namespace suborno::tsf {

// Refcounted window-class registration for classes owned by this DLL.
//
// A fixed class name is unsafe across a DLL unload/reload cycle inside
// one host process: process termination is the only point at which
// Windows guarantees registered classes are unregistered, so a class
// left behind by an unloaded copy keeps its old lpfnWndProc. The next
// load's RegisterClassExW then fails with ERROR_CLASS_ALREADY_EXISTS
// and CreateWindowExW silently builds windows on that stale procedure,
// which points into the previous (possibly updated or remapped) DLL
// image. Unregistering from DllMain is not the answer either: it runs
// under the loader lock while windows of the class may still exist.
//
// Instead every fresh registration gets a versioned name unique to
// this load (process, module base, performance counter, generation),
// retrying with a bumped generation if a stale class from an earlier
// load somehow collides. Release() unregisters the class once the
// last window using it is gone; if that unregister still fails (a
// window outlived its owner), the name is abandoned and never reused,
// so the next Acquire() registers a fresh class bound to this load's
// window procedure rather than resurrecting the stale one.
//
// Pairing contract: each successful Acquire() must be matched by one
// Release() after the window created from the returned name has been
// destroyed. The returned name stays valid while the reference is
// held. One instance per logical class, held as a process-wide static
// object in the owning translation unit.
class DllWindowClass {
public:
  DllWindowClass() = default;
  DllWindowClass(const DllWindowClass &) = delete;
  DllWindowClass &operator=(const DllWindowClass &) = delete;

  // Registers the class on first use, otherwise adds a reference to
  // the live registration. Returns the class name, or nullptr when
  // registration failed and no window may be created.
  const wchar_t *Acquire(const wchar_t *baseName, WNDPROC windowProc, UINT style,
                         HCURSOR cursor) noexcept {
    AcquireSRWLockExclusive(&lock_);
    if (refCount_ > 0) {
      ++refCount_;
      ReleaseSRWLockExclusive(&lock_);
      return name_;
    }
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    for (unsigned attempt = 0; attempt < 8; ++attempt) {
      const HRESULT formatResult = StringCchPrintfW(
          name_, ARRAYSIZE(name_), L"%s.%lx.%Ix.%llx.%u", baseName,
          static_cast<unsigned long>(GetCurrentProcessId()),
          reinterpret_cast<UINT_PTR>(g_dllInstance),
          static_cast<unsigned long long>(counter.QuadPart), generation_ + attempt);
      if (FAILED(formatResult)) {
        break;
      }
      WNDCLASSEXW windowClass{};
      windowClass.cbSize = sizeof(windowClass);
      windowClass.style = style;
      windowClass.lpfnWndProc = windowProc;
      windowClass.hInstance = g_dllInstance;
      windowClass.hCursor = cursor;
      windowClass.lpszClassName = name_;
      if (RegisterClassExW(&windowClass) != 0) {
        generation_ += attempt + 1;
        refCount_ = 1;
        ReleaseSRWLockExclusive(&lock_);
        return name_;
      }
      if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        break;
      }
      // A stale class from an earlier load owns this exact name; do
      // not create windows on it. Bump the generation and retry.
    }
    name_[0] = L'\0';
    ReleaseSRWLockExclusive(&lock_);
    return nullptr;
  }

  // Drops one reference, unregistering the class when the last one
  // goes away. The caller must have destroyed its window first:
  // UnregisterClassW fails while windows of the class exist, in
  // which case the name is abandoned (see class comment).
  void Release() noexcept {
    AcquireSRWLockExclusive(&lock_);
    if (refCount_ > 0 && --refCount_ == 0) {
      UnregisterClassW(name_, g_dllInstance);
      name_[0] = L'\0';
    }
    ReleaseSRWLockExclusive(&lock_);
  }

private:
  SRWLOCK lock_ = SRWLOCK_INIT;
  wchar_t name_[128] = {};
  unsigned refCount_ = 0;
  unsigned generation_ = 0;
};

} // namespace suborno::tsf
