# Test Plan — Suborno IME

## 1. Automated C++23 Test Suites (Runnable in Linux & Windows)

1. **Unicode & Grapheme Cluster Suite (`tests/test_unicode.cpp`)**:
   - UTF-8 <-> UTF-16 <-> UTF-32 roundtrips, surrogate pairs, invalid sequences.
   - Bengali consonant, vowel, kar, hasanta, nukta, ZWJ/ZWNJ classification.
   - Grapheme cluster boundary detection and cluster-aware backspace.
   - Consecutive kar sign normalization (`RemoveConsecutiveKarSigns` UTF-32 fix).
2. **Borno Phonetic Suite (`tests/test_borno_phonetic.cpp`)**:
   - Consonants, vowels, vowel signs, conjuncts, reph, rakar, phala, aspirated pairs.
   - Backslash escape handling (`\`, `\\`, `\\\`), autocorrect integration, consecutive kar fix.
3. **Avro Phonetic Suite (`tests/test_avro_phonetic.cpp`)**:
   - Standard Avro transliteration rules, `o` contextual behavior, conjuncts (`ksh`, `ng`, `gy`, `rri`), English passthrough (`ac.json`), autocorrect.
4. **Khipro Suite (`tests/test_khipro.cpp`)**:
   - `bn-khipro.mim` S-expression parsing, state transitions, compositional conjuncts, diacritics.
5. **National (Jatiyo) & Probhat Suite (`tests/test_fixed_layouts.cpp`)**:
   - BCC National/Jatiyo keymap verification, Probhat keymap verification.
   - Normal vs Traditional typing styles (pre-base `ি/ে/ৈ` before 1, 2, and 3+ consonant conjuncts, `ো/ৌ` synthesis, reph, `্র`/`্য` reordering).
6. **IME Session & Performance Suite (`tests/test_ime_engine.cpp`)**:
   - Composition start/update/commit/cancel, backspace, candidate generation, IME enable/disable, throughput/latency microbenchmarks.
7. **Golden Regression Corpus (`tests/test_golden_corpus.cpp`)**:
   - Common words, conjunct-heavy words, proper nouns, full sentences, Bangla/English mixed text, punctuation, digits, edge cases.

## 2. Windows Runtime & Installer Verification Matrix (Requires Windows 10/11 x64 + MSVC + ISCC)

- Build the Win32 host and legacy TSF DLL; verify the installer does not register the DLL and removes legacy COM/profile keys.
- With the Suborno host running, select Borno and Avro from the Top Bar and verify Bengali Unicode in Notepad, WordPad, VS Code, Chrome, Edge, and Windows Terminal.
- Capture and visually inspect five full-desktop screenshots, including the taskbar, for an unwanted Windows input indicator.
- Verify clean install, upgrade from a previous TSF-based release, silent install (`/VERYSILENT`), uninstall, user-data preservation, and failure rollback.
- Secure-desktop, elevated-app, mixed-DPI, and accessibility behavior require additional manual Windows acceptance.
