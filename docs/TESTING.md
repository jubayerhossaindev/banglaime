# Testing & Verification Guide

Suborno IME separates testing into two tiers:
1. **Cross-Platform C++20 Engine & Regression Suite (`tests/`)** — Executable on both Linux and Windows.
2. **Windows TSF Host & Inno Setup Runtime Matrix** — Requires Windows 10/11 x64 + MSVC + Windows SDK + Inno Setup 6.

## 1. Executed & Passing in Current Environment (Linux x86_64, `g++ 12.2.0`)

Command executed:

```bash
bash scripts/run_tests.sh
```

Latest verified result:
- **Compiler**: `g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic` (zero errors, zero warnings)
- **Test Summary**: `Total=21 Passed=21 Failed=0 Duration=31ms`
- **Performance Benchmark (`ImeEngine::PerformanceMeasurement`)**:
  - Asset Load (`ac.json` + `bn-khipro.mim`): `2598 us` (~2.6 ms)
  - Average Word Transliteration (2,000 iterations): `3.5595 us` (~0.0036 ms)

### Covered Automated Test Modules
- `tests/test_unicode.cpp` — UTF-8/UTF-16/UTF-32 roundtrips, supplementary plane handling, code-point kar deduplication (`NormalizeConsecutiveKarsUtf8`).
- `tests/test_borno_phonetic.cpp` — Borno Phonetic vowels/consonants, conjuncts/reph/phala, kar normalization, backslash escapes, `ac.json` autocorrect.
- `tests/test_avro_phonetic.cpp` — Avro transliteration, `0.8` decimal digit fix, `ac.json` autocorrect, passthrough.
- `tests/test_khipro.cpp` — `bn-khipro.mim` S-expression loading, compositional words (`baxla` -> `বাংলা`), khondotta (`t/` -> `ৎ`), conjuncts (`kkh` -> `ক্ষ`), slicer (`kkh/` -> `কখ`), separator (`k;kh`), phola (`kr`, `kz`), reph (`rrk`, `rz`), explicit hasanta (`kqqnf`).
- `tests/test_fixed_layouts.cpp` — National & Probhat Normal/Traditional modes including 3-consonant clusters (`djgNgm` -> `ক্ষ্মি`, `ckgvf` -> `ত্রো`, `ik/S/m` -> `ক্ষ্মি`), reph, and phalas.
- `tests/test_ime_engine.cpp` — Composition buffer lifecycle, backspace, safe commit on layout switch & `Ctrl+Alt+B` toggle, candidate generation/selection, 2,000-iteration performance check.
- `tests/test_golden_corpus.cpp` — Bangla sentence and proper noun corpus across Borno Phonetic and Avro Phonetic.

## 2. Pending / Blocked Windows Verification Matrix

The following checks **cannot** run in a Linux-only container (no MSVC, Windows SDK, `ISCC.exe`, or live Windows TSF session) and must be executed on Windows 10/11 x64 before release sign-off:

| Check | Requirement / Command | Status |
| --- | --- | --- |
| Windows x64 Release Build (`Suborno.exe`, `SubornoTSF.dll`) | `scripts\build_windows.bat` (MSVC + WinSDK) | `BLOCKED` (Linux host) |
| Windows CTest Execution | `ctest --test-dir build\win-x64-release --output-on-failure` | `BLOCKED` (Linux host) |
| Inno Setup Compilation (`Suborno-Setup-x64.exe`) | `scripts\build_installer.bat` (`ISCC.exe`) | `BLOCKED` (Linux host) |
| Live TSF Registration & Typing in Notepad / Word / Chrome / VS Code | Manual/UI test on Windows 10/11 x64 | `BLOCKED` (No Windows UI) |
| Clean Install, Upgrade, Silent Install, & Clean Uninstall | `Suborno-Setup-x64.exe` & `unins000.exe` | `BLOCKED` (No Windows OS) |
