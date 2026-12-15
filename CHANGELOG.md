# Changelog

All notable changes to **Suborno IME** are documented in this file.

## [Unreleased]

### Improved
- Moved the canonical portable engine, Windows TSF adapter, and native host to `engine/`, `platform/windows/tsf/`, and `apps/desktop/`; grouped legacy layout parsers under `layouts/`, runtime source files under `resources/`, and shared legacy support under `infrastructure/`.
- Added CMake 3.25+ Ninja configure/build/test presets and integrated the portable layout regression suite into root CTest.
- Added opt-in GCC/Clang AddressSanitizer, UndefinedBehaviorSanitizer, and gcov coverage configurations for the portable engine tests.
- Added portable layout regressions and sanitizer/coverage runs to Linux CI.
- Reworked the root README with canonical C++23 build/test instructions and clarified the separate legacy project status.

### Fixed
- Reject malformed JSON escapes, control characters, trailing commas, missing separators, and trailing data when loading autocorrect dictionaries; valid UTF-16 surrogate pairs remain supported.
- Clamp invalid and duplicate enabled layouts without an intermediate allocation, and normalize an invalid current layout and typing style.

## [1.0.6] - 2026-12-12

### Fixed
- Register all five Suborno TSF input profiles under the user's existing English (United States) language (`0x0409`).
- Keep all five Bangla typing layouts available without adding a Bengali Windows language or language pack.


## [1.0.4] - 2026-12-11

### Fixed
- Removed reboot-deferred `restartreplace` payload flags; the installer uses Windows Restart Manager and fails cleanly if files cannot be closed for replacement.
- Explicitly disabled automatic machine restarts during install, upgrade and uninstall.
- Reworked Windows installer E2E to install the genuine 1.0.2 package, upgrade it in place to 1.0.4, verify the five-to-one TSF profile migration, test all five internal layouts, then uninstall and verify COM/TSF cleanup and user-data preservation.

## [1.0.3] - 2026-12-11

### Fixed
- Windows input switching now registers one **English (United States) → Suborno** TSF profile instead of exposing five separate layout entries.
- Upgrade registration removes the four legacy Avro, Khipro, National and Probhat profiles while preserving the selected internal layout.
- Borno Phonetic, Avro Phonetic, Khipro, National and Probhat remain selectable from the Suborno tray menu.
- Windows integration tests activate one TSF profile and verify real typing across all five internal layouts.

## [1.0.2] - 2026-12-11

### Fixed
- Replaced the nested installer-to-tray shutdown callback with Inno Setup's Windows Restart Manager so silent upgrades close processes holding Suborno binaries before replacement.
- Disabled automatic tray-host restart during upgrades to avoid leaving an old process running against newly installed files.
- Added explicit CI verification of custom-path in-place upgrades using Restart Manager and per-user-data preservation.

## [1.0.1] - 2026-12-11

### Fixed
- The installer now shuts down an existing tray process completely before replacing files and uses the selected installation directory, including custom paths.
- Per-user autostart remains controlled by the native Settings UI; the machine-wide installer no longer writes to HKCU.
- Uninstallation preserves per-user settings and dictionaries instead of deleting whichever HKCU profile happens to be elevated.
- Updated CI action runtimes and made Windows toolchain discovery self-contained.

### Verified
- Native TSF input remains registered under the built-in English (United States) language profile only.
- No global keyboard hooks or synthetic key injection are used by the TSF keyboard-processing path.

## [1.0.0] - 2026-12-09 (Pre-Release / Windows Build Pending)

### Added
- Portable C++20 Bangla typing engine (`src/engine/`) covering Borno Phonetic, Avro Phonetic, Khipro (`bn-khipro.mim`), National (Jatiyo), and Probhat layouts.
- Native Windows x64 TSF/COM Input Processor (`SubornoTSF.dll`) supporting `ITfTextInputProcessorEx`, `ITfKeyEventSink`, `ITfCompositionSink`, `ITfDisplayAttributeProvider`, Language Bar menu, Per-Monitor DPI-aware candidate popup, and `Ctrl+Alt+B` preserved-key toggle.
- Native Win32 host application (`Suborno.exe`) with system tray icon, quick control panel, layout settings dialog, keymap reference dialog, and About/License attribution dialog.
- Production Inno Setup 6 x64 installer (`installer/windows/suborno_installer.iss` -> `Suborno-Setup-x64.exe`) with stable AppId upgrades, silent downgrade protection, post-install COM/TSF registration verification + rollback, and optional user-data preservation on uninstall (`/PURGEUSERDATA`).
- Automated C++20 unit, regression, golden-corpus, and benchmark suite (`tests/`, 21/21 passing on Linux `g++ 12.2.0`).

### Fixed (Relative to Upstream BornoTSF Audit)
- Replaced byte-level kar deduplication in Borno Phonetic with UTF-32 code-point normalization (`NormalizeConsecutiveKarsUtf8`).
- Fixed missing digit `'8'` and bitwise `&` bug in Avro Phonetic number parsing; isolated mutable session state into thread-safe `AvroSession`.
- Replaced `boost::wregex` in National/Probhat layouts with zero-dependency C++20 cluster matching supporting 3+ consonant conjuncts under Traditional kar ordering.
- Fixed Khipro MIM parser handling for `?` character literals (`?্`), relative deletes/moves (`@-`, `@-2`, `@-3`, `@-4`, `@-5`), quoted `\"` / `\\` escapes, and `(cond (1 ...))` default branches.
- Eliminated `System32`/`SysWOW64` DLL deployment in favor of `{app}` installation with safe 64-bit `regsvr32` rollback.
- Fixed `<initguid.h>` header inclusion and UTF-8 `%APPDATA%` filesystem path resolution for non-ASCII Windows user profiles.
