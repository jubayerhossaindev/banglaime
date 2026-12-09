# Test Plan — Suborno IME

## 1. Automated C++20 Test Suites (Runnable in Linux & Windows)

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
   - Composition start/update/commit/cancel, backspace, Ctrl+Backspace, candidate generation, `Ctrl+Alt+B` switching without text loss, throughput/latency microbenchmarks.
7. **Golden Regression Corpus (`tests/test_golden_corpus.cpp`)**:
   - Common words, conjunct-heavy words, proper nouns, full sentences, Bangla/English mixed text, punctuation, digits, edge cases.

## 2. Windows Runtime & Installer Verification Matrix (Requires Windows 10/11 x64 + MSVC + ISCC)

- Live `SubornoTSF.dll` COM + TSF registration & cleanup (`regsvr32`, `ITfInputProcessorProfileMgr`).
- Typing in Notepad, Word, VS Code, Chrome, Edge.
- Per-Monitor DPI CandidateWindow positioning and UI Automation accessibility.
- `Suborno-Setup-x64.exe` fresh install, upgrade, reinstall, silent install (`/VERYSILENT`), uninstall, user data preservation, failure rollback.
- Marked `BLOCKED` in this Linux container with exact reproduction commands for Windows verification.
