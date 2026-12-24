// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SUBORNO_CORE_COMMON_MAPPED_FILE_H
#define SUBORNO_CORE_COMMON_MAPPED_FILE_H

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace suborno::engine {

// A read-only memory mapping of one file: the bytes are the OS page
// cache, shared by every process that maps the same file, and only
// the pages actually touched are read from disk. This is how the
// sorted .sbd dictionary reaches the keystroke path with no parse
// step, no copy and no per-entry allocation.
//
// The portable core must not include Windows.h (architecture gate),
// so the Windows implementation declares the handful of Win32 entry
// points it needs itself; the POSIX implementation uses mmap(2).
class MappedFile {
public:
  MappedFile() = default;

  // Default byte cap: the binary-dictionary loader cap. A mapping
  // larger than this is never a legitimate dictionary image.
  static constexpr std::size_t kDefaultMaxBytes = 128ULL * 1024ULL * 1024ULL;

  // Maps the regular file at a UTF-8 path, at most maxBytes of it.
  // The type and size are checked on the opened handle itself, not
  // on the path beforehand, so swapping the path for a FIFO, device
  // or oversized file between a caller's stat and this open cannot
  // block the caller or map unbounded bytes: anything that is not a
  // non-empty regular file within the cap yields an empty mapping,
  // which callers treat as load failure. (A file truncated in place
  // after mapping can still fault on access; that is inherent to
  // mmap and no path-based check can close it.)
  [[nodiscard]] static MappedFile Open(const std::string &utf8Path,
                                       std::size_t maxBytes = kDefaultMaxBytes);

  [[nodiscard]] bool IsOpen() const {
    return !bytes_.empty();
  }
  [[nodiscard]] std::span<const std::byte> Bytes() const {
    return bytes_;
  }
  // Keeps the mapping alive for as long as a view over Bytes() is
  // in use, matching the owner pattern of the lexicon pack loader.
  [[nodiscard]] std::shared_ptr<const void> Owner() const {
    return owner_;
  }

private:
  std::shared_ptr<const void> owner_;
  std::span<const std::byte> bytes_;
};

} // namespace suborno::engine

#endif // SUBORNO_CORE_COMMON_MAPPED_FILE_H
