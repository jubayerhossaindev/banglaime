// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room interpreter for the Khipro compositional layout. It executes the
// declarative rule file resources/layouts/phonetic/bn-khipro.mim, which is a
// separate work distributed under the MIT License:
//   Copyright (c) 2024 rank_coder
// The full MIT notice is retained verbatim at the top of that file and must
// accompany every copy of it. This interpreter shares no code with the layout
// file or with any earlier implementation; only the externally observable
// conversion behaviour is reproduced.

#ifndef SRC_CORE_PHONETIC_KHIPROENGINE_H
#define SRC_CORE_PHONETIC_KHIPROENGINE_H

#include <memory>
#include <string>
#include <string_view>

namespace suborno::engine {

namespace khipro_detail {
struct Program; // compiled rule program, defined in KhiproEngine.cpp
} // namespace khipro_detail

// Converts Latin key sequences to Bengali text by interpreting a Khipro
// (.mim) rule program: named key maps plus a small state machine whose
// transitions run declarative actions (insert, delete, move, set, shift,
// conditional branches).
//
// A successfully loaded program is immutable and shared between copies, so
// Convert() is const and safe to call concurrently on the same engine.
// Loading is transactional: a malformed or stateless specification is
// rejected and the previously loaded program, if any, keeps serving.
class KhiproEngine {
public:
  KhiproEngine();
  ~KhiproEngine();
  KhiproEngine(const KhiproEngine &other);
  KhiproEngine &operator=(const KhiproEngine &other);
  KhiproEngine(KhiproEngine &&other) noexcept;
  KhiproEngine &operator=(KhiproEngine &&other) noexcept;

  // Reads the rule file at the given UTF-8 path. Returns false, leaving any
  // current program untouched, when the file is missing, empty, larger than
  // the safety limit, or not a valid specification.
  bool LoadFromFile(const std::string &mimPath);

  // Compiles a specification held in memory, with the same transactional
  // guarantee as LoadFromFile.
  bool LoadFromSpec(std::string_view specText);

  [[nodiscard]] bool IsLoaded() const noexcept {
    return program_ != nullptr;
  }

  // Converts one key sequence. With no program loaded (or for empty input)
  // the input is returned unchanged.
  [[nodiscard]] std::string Convert(std::string_view input) const;

private:
  std::shared_ptr<const khipro_detail::Program> program_;
};

} // namespace suborno::engine

#endif // SRC_CORE_PHONETIC_KHIPROENGINE_H
