// SPDX-License-Identifier: GPL-3.0-or-later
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
#pragma once

#include <string>

inline bool getAutoCorrect(const std::string &input, std::string &output) {
  output = input;
  return false;
}
