// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Golden-digest helpers for exhaustive key-space regression tests.
//
// Each test feeds every input in a fixed alphabet (all 1-3 character
// combinations, or 1-2 for the fixed layouts) through the production
// converter and folds the (input, output) pairs into one FNV-1a digest
// per leading character. The expected digests are pinned constants in
// the test files: they freeze the exact byte-for-byte output for the
// whole key space without storing hundreds of thousands of expected
// strings, and a mismatch names the leading character whose chunk
// changed so the regression can be bisected quickly.
//
// Updating a digest is a deliberate act: it means the converter's
// output changed for at least one input in that chunk. Review the
// change, confirm it is intended, and only then re-pin the digest.

#ifndef SUBORNO_TESTS_GOLDEN_DIGEST_H
#define SUBORNO_TESTS_GOLDEN_DIGEST_H

#include "test_framework.h"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

namespace suborno::test {

class GoldenDigest {
public:
  void Add(std::string_view input, std::string_view output) {
    for (const char byte : input) {
      Mix(static_cast<unsigned char>(byte));
    }
    Mix(0xFF);
    for (const char byte : output) {
      Mix(static_cast<unsigned char>(byte));
    }
    Mix(0xFE);
    ++count_;
  }

  [[nodiscard]] std::uint64_t Value() const {
    return hash_;
  }
  [[nodiscard]] std::size_t Count() const {
    return count_;
  }

private:
  void Mix(unsigned char byte) {
    hash_ ^= byte;
    hash_ *= 1099511628211ULL;
  }

  std::uint64_t hash_ = 14695981039346656037ULL;
  std::size_t count_ = 0;
};

// Runs every 1-, 2- and 3-character input over `alphabet` (in nested
// order, grouped by leading character) and compares each chunk digest
// against `expectedDigests`, which must hold one entry per alphabet
// character, in alphabet order. Returns the total number of inputs.
template <typename Convert>
std::size_t ExpectGoldenKeySpace3(std::string_view alphabet, const Convert &convert,
                                  const std::uint64_t *expectedDigests, const char *label) {
  std::size_t total = 0;
  for (std::size_t index = 0; index < alphabet.size(); ++index) {
    const char first = alphabet[index];
    GoldenDigest digest;
    const std::string single(1, first);
    digest.Add(single, convert(single));
    for (const char second : alphabet) {
      const std::string pair{first, second};
      digest.Add(pair, convert(pair));
      for (const char third : alphabet) {
        const std::string triple = pair + third;
        digest.Add(triple, convert(triple));
      }
    }
    total += digest.Count();
    if (digest.Value() != expectedDigests[index]) {
      std::cerr << "[GOLDEN] " << label << " chunk for leading character '" << first
                << "' changed: expected digest 0x" << std::hex << expectedDigests[index]
                << ", got 0x" << digest.Value() << std::dec << " over " << digest.Count()
                << " inputs\n";
      throw Failure("golden key-space digest mismatch");
    }
  }
  return total;
}

// Same contract as ExpectGoldenKeySpace3, for 1- and 2-character inputs.
template <typename Convert>
std::size_t ExpectGoldenKeySpace2(std::string_view alphabet, const Convert &convert,
                                  const std::uint64_t *expectedDigests, const char *label) {
  std::size_t total = 0;
  for (std::size_t index = 0; index < alphabet.size(); ++index) {
    const char first = alphabet[index];
    GoldenDigest digest;
    const std::string single(1, first);
    digest.Add(single, convert(single));
    for (const char second : alphabet) {
      const std::string pair{first, second};
      digest.Add(pair, convert(pair));
    }
    total += digest.Count();
    if (digest.Value() != expectedDigests[index]) {
      std::cerr << "[GOLDEN] " << label << " chunk for leading character '" << first
                << "' changed: expected digest 0x" << std::hex << expectedDigests[index]
                << ", got 0x" << digest.Value() << std::dec << " over " << digest.Count()
                << " inputs\n";
      throw Failure("golden key-space digest mismatch");
    }
  }
  return total;
}

} // namespace suborno::test

#endif // SUBORNO_TESTS_GOLDEN_DIGEST_H
