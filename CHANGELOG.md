# Changelog

All notable changes to **Suborno IME** are documented in this file.

## [Unreleased]

### Changed (2026-12-26)

- Product version is now 0.1.0 (Bangla UI ০.১.০, Windows file version 0.1.0.0), single source src/core/common/SubornoVersion.h. An older installed 1.0.8 migrates to 0.1.0 without a downgrade block or fear message; settings and learned words are preserved. The DLL filename stays SubornoIME.dll with no version in it.

### Fixed

- TSF profile LANGID is now Bangla (Bangladesh) 0x0845. Proven on a real Windows 10 PC (2026-12-23): under English (US) 0x0409, CUAS apps (Notepad/WordPad) never dispatched keys to the Suborno sink; under 0x0845 Notepad types Bangla. Stale 0x0409 registrations are removed on upgrade/uninstall, and explicit Top Bar layout selection session-activates the profile so the menu click cannot deactivate Suborno in the foreground app. Key translation no longer loads the English keyboard layout inside OnTestKeyDown (that deactivated the Bangla profile and ate the first letter on the user PC); it uses Suborno's own US QWERTY table.
- Corrected the Khipro differential test asset path to the checked-in resources/layouts/phonetic/bn-khipro.mim file.
- Aligned installer and Windows E2E checks with the 1.0.8 versioned TSF DLL filename.
- Replaced obsolete direct-compiler test instructions with the canonical CMake/CTest verification path.
- Preserved per-user preferences, dictionaries, AppData and startup settings during elevated machine-wide uninstall.

### Changed

- Full UI/UX redesign on one design system (owner decision 2026-12-25): every window keeps its structure, options, keys and flow, with a modern skin. Only Light, Dark and Green themes are offered (saved legacy themes migrate to the nearest one); compact Top Bar pill with the red/green স logo, gear and close; candidate list vertical under the caret with numbers, highlight and fade/slide animation; on-screen keyboard with ENG/বাংলা pills and wide rounded keys; Settings cards and toggle switches; the স logo is used everywhere including EXE, installer, shortcuts, tray and the .sbd icon. See docs/DESIGN_SYSTEM.md.
- Borno Phonetic is no longer offered in the Top Bar, tray, language bar, Welcome, or Layout Editor (owner decision 2026-12-25). Its engine code and reserved LayoutId value 1 stay in the repository; a saved Borno layout migrates to Avro. Avro, Khipro, National, and Probhat remain.

- Uninstall keeps settings and learned words by default; the "সব data মুছে ফেলো" opt-in (or /DELETEALLDATA=1) deletes them. DLL, program files and TSF profile are always removed and English is restored.
- Installed TSF DLL renamed from SubornoTSF-1.0.8.dll to SubornoIME.dll (no version in the filename and distinct from BornoTSF, owner decision 2026-12-23); upgrades remove the old DLL and re-register the COM path.
- Consolidated the native application around the C++23 modular-monolith source tree: portable engine, application services, infrastructure, Windows presentation, native Windows integration, desktop host and diagnostics app.
- Made the root CMake project consume the canonical version definition in cmake/Version.cmake.
- Updated Linux, Windows MSVC and Windows Clang verification to use the current C++23 build and test structure.

### Added

- MVP Settings: Help tab with Bug Report (copyable report, no typed text, no repository link), Contact, Help/keymap, Privacy and About; Suggestion and Autocorrect toggles; candidate count 6 or 9; learnt words view/clear in Settings; settings reset and plain-text export/import; default layout; Top Bar show/hide; on-screen keyboard size 75-150%; Large Text and Reduce Animation; Welcome again.

- Added pinned upstream differential tests for Avro Phonetic and Khipro, including a broad Khipro one-, two- and three-key input space.
- Added native Windows verification for all five TSF profile GUIDs under the existing English (US) language identity (LANGID 0x0409).
- Added physical Top Bar click-to-typing coverage for Borno, Avro, Khipro, National and Probhat across the desktop application matrix.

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
- Native Windows x64 TSF/COM Input Processor (`SubornoIME.dll`) supporting `ITfTextInputProcessorEx`, `ITfKeyEventSink`, `ITfCompositionSink`, `ITfDisplayAttributeProvider`, Language Bar menu, Per-Monitor DPI-aware candidate popup, and `Ctrl+Alt+B` preserved-key toggle.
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
