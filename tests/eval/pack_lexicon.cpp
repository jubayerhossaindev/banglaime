// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Build-time tool: converts the source lexicon TSV into the binary
// SUBDAT1 pack (double-array trie + front-coded pool + quantized
// weights) that the runtime memory-maps. The TSV stays the auditable
// source form in the repository; no JSON is read at runtime.
//
//   suborno_pack_lexicon <lexicon.tsv> <lexicon.pack>

#include "SuggestionEngine.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

int main(int argc, char *const *argv) {
  if (argc != 3) {
    std::cerr << "usage: pack_lexicon <lexicon.tsv> <lexicon.pack>\n";
    return 2;
  }
  const std::ifstream in(argv[1], std::ios::binary);
  std::ostringstream buffer;
  buffer << in.rdbuf();
  suborno::engine::SuggestionEngine engine;
  if (!engine.LoadLexiconTsv(buffer.str()) || engine.LexiconSize() == 0) {
    std::cerr << "lexicon TSV failed to load\n";
    return 1;
  }
  const std::string pack = engine.SerializeLexiconPack();
  std::ofstream out(argv[2], std::ios::binary);
  out.write(pack.data(), static_cast<std::streamsize>(pack.size()));
  if (!out) {
    std::cerr << "could not write pack\n";
    return 1;
  }
  std::cout << "entries=" << engine.LexiconSize() << " pack_bytes=" << pack.size() << "\n";
  return 0;
}
