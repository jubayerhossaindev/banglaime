// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MappedFile.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <utility>

#ifdef _WIN32
#include <cstdint>
#include <limits>

// Minimal Win32 declarations: the portable core cannot include
// Windows.h, and these entry points are all a read-only file
// mapping needs. Signatures match the SDK exactly (HANDLE is void*,
// DWORD is unsigned long, BOOL is int).
extern "C" {
__declspec(dllimport) void *CreateFileW(const wchar_t *fileName, unsigned long desiredAccess,
                                        unsigned long shareMode, void *securityAttributes,
                                        unsigned long creationDisposition,
                                        unsigned long flagsAndAttributes, void *templateFile);
__declspec(dllimport) int GetFileSizeEx(void *file, std::int64_t *fileSize);
__declspec(dllimport) unsigned long GetFileType(void *file);
__declspec(dllimport) void *CreateFileMappingW(void *file, void *securityAttributes,
                                               unsigned long protect, unsigned long maximumSizeHigh,
                                               unsigned long maximumSizeLow, const wchar_t *name);
__declspec(dllimport) void *MapViewOfFile(void *mapping, unsigned long desiredAccess,
                                          unsigned long fileOffsetHigh, unsigned long fileOffsetLow,
                                          std::size_t numberOfBytes);
__declspec(dllimport) int UnmapViewOfFile(const void *baseAddress);
__declspec(dllimport) int CloseHandle(void *object);
__declspec(dllimport) int MultiByteToWideChar(unsigned int codePage, unsigned long flags,
                                              const char *multiByte, int multiByteLength,
                                              wchar_t *wideChar, int wideCharLength);
}
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace suborno::engine {
namespace {

#ifdef _WIN32
constexpr unsigned long kGenericRead = 0x80000000UL;
constexpr unsigned long kFileShareRead = 0x00000001UL;
// A mapped file without delete sharing cannot be deleted while any
// host process holds the mapping, which would leave autocorrect.sbd
// behind at uninstall. Delete sharing lets the directory entry go
// while existing mappings keep reading until they unmap.
constexpr unsigned long kFileShareDelete = 0x00000004UL;
constexpr unsigned long kOpenExisting = 3UL;
constexpr unsigned long kFileAttributeNormal = 0x00000080UL;
constexpr unsigned long kPageReadonly = 0x00000002UL;
constexpr unsigned long kFileMapRead = 0x00000004UL;
constexpr unsigned int kCodePageUtf8 = 65001U;
// GetFileType result for a disk file; pipes, character devices and
// unknown handles report other values and must never be mapped.
constexpr unsigned long kFileTypeDisk = 0x0001UL;

std::wstring Utf8ToWide(const std::string &utf8) {
  if (utf8.empty() || utf8.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    return {};
  }
  const int length =
      MultiByteToWideChar(kCodePageUtf8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  if (MultiByteToWideChar(kCodePageUtf8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(),
                          length) != length) {
    return {};
  }
  return wide;
}

struct WindowsMapping {
  void *file = nullptr;
  void *mapping = nullptr;
  void *view = nullptr;
  std::size_t size = 0;

  ~WindowsMapping() {
    if (view != nullptr) {
      UnmapViewOfFile(view);
    }
    if (mapping != nullptr) {
      CloseHandle(mapping);
    }
    if (file != nullptr) {
      CloseHandle(file);
    }
  }
};
#else
struct PosixMapping {
  void *view = nullptr;
  std::size_t size = 0;

  ~PosixMapping() {
    if (view != nullptr) {
      munmap(view, size);
    }
  }
};
#endif

} // namespace

MappedFile MappedFile::Open(const std::string &utf8Path, std::size_t maxBytes) {
  MappedFile result;
  if (maxBytes == 0) {
    return result;
  }
#ifdef _WIN32
  const std::wstring widePath = Utf8ToWide(utf8Path);
  if (widePath.empty()) {
    return result;
  }
  auto holder = std::make_shared<WindowsMapping>();
  holder->file = CreateFileW(widePath.c_str(), kGenericRead, kFileShareRead | kFileShareDelete,
                             nullptr, kOpenExisting, kFileAttributeNormal, nullptr);
  if (holder->file == nullptr || holder->file == reinterpret_cast<void *>(-1)) {
    holder->file = nullptr;
    return result;
  }
  // Type and size from the opened handle: a path swapped for a
  // pipe/device/oversized file after any caller-side stat fails
  // closed here instead of being mapped.
  std::int64_t fileSize = 0;
  if (GetFileType(holder->file) != kFileTypeDisk || GetFileSizeEx(holder->file, &fileSize) == 0 ||
      fileSize <= 0 || std::cmp_greater(fileSize, maxBytes)) {
    return result;
  }
  holder->size = static_cast<std::size_t>(fileSize);
  holder->mapping = CreateFileMappingW(holder->file, nullptr, kPageReadonly, 0, 0, nullptr);
  if (holder->mapping == nullptr) {
    return result;
  }
  holder->view = MapViewOfFile(holder->mapping, kFileMapRead, 0, 0, 0);
  if (holder->view == nullptr) {
    return result;
  }
  result.bytes_ =
      std::span<const std::byte>(static_cast<const std::byte *>(holder->view), holder->size);
  result.owner_ = std::move(holder);
#else
  // O_NONBLOCK so opening a FIFO (swapped in after a caller's stat,
  // or named directly) returns immediately instead of blocking until
  // a writer appears; the fstat regular-file check then refuses it.
  // For a regular file the flag has no effect on reads or mmap.
  const int fd = open(utf8Path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0) {
    return result;
  }
  struct stat info{};
  if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
      std::cmp_greater(info.st_size, maxBytes)) {
    close(fd);
    return result;
  }
  const auto size = static_cast<std::size_t>(info.st_size);
  void *view = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (view == MAP_FAILED) {
    return result;
  }
  auto holder = std::make_shared<PosixMapping>();
  holder->view = view;
  holder->size = size;
  result.bytes_ = std::span<const std::byte>(static_cast<const std::byte *>(view), size);
  result.owner_ = std::move(holder);
#endif
  return result;
}

} // namespace suborno::engine
