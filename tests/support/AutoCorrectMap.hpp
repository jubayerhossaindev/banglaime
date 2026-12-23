// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// Suborno's own test-only autocorrect stub (not upstream code).
//
// The remaining reference headers under tests/upstream_reference/ expect the
// host to provide getAutoCorrect; the differential tests run with
// autocorrect disabled on both sides, so this stub always reports "no
// correction" and echoes the input. Production Suborno autocorrect is
// covered by its own tests. The header keeps its historical file name and
// function signature only because the reference headers include/declare it
// that way; it lives in tests/support/ so it is not mistaken for oracle
// code, and it can be deleted together with the last reference header.
#ifndef SUBORNO_TESTS_SUPPORT_AUTO_CORRECT_MAP_HPP
#define SUBORNO_TESTS_SUPPORT_AUTO_CORRECT_MAP_HPP

#include <string>

inline bool getAutoCorrect(const std::string &input, std::string &output) {
  output = input;
  return false;
}

#endif // SUBORNO_TESTS_SUPPORT_AUTO_CORRECT_MAP_HPP
