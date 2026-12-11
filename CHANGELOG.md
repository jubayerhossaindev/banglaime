# Changelog

All notable changes to **Suborno IME** are documented in this file.

## [1.0.0] - 2026-12-09 (Pre-Release / Manual Acceptance Pending)

### Added
- Portable C++23 Bangla typing engine (`src/engine/`) covering Borno Phonetic, Avro Phonetic, Khipro (`bn-khipro.mim`), National (Jatiyo), and Probhat layouts.
- Native Windows x64 TSF/COM Input Processor (`SubornoTSF.dll`) supporting `ITfTextInputProcessorEx`, `ITfKeyEventSink`, `ITfCompositionSink`, `ITfDisplayAttributeProvider`, Language Bar menu, Per-Monitor DPI-aware candidate popup, and `Ctrl+Alt+B` preserved-key toggle.
- Native Win32 host application (`Suborno.exe`) with system tray icon, quick control panel, layout settings dialog, keymap reference dialog, and About/License attribution dialog.
- Production Inno Setup 6 x64 installer (`installer/windows/suborno_installer.iss` -> `Suborno-Setup-x64.exe`) with stable AppId upgrades, silent downgrade protection, post-install COM/TSF registration verification + rollback, and strict separation of machine-wide registration from per-user settings.
- Automated C++23 unit, regression, golden-corpus, and benchmark suite (`tests/`, 31/31 passing on Linux `g++ 13.3.0` and Windows MSVC).

### Fixed (Relative to Upstream BornoTSF Audit)
- Replaced byte-level kar deduplication in Borno Phonetic with UTF-32 code-point normalization (`NormalizeConsecutiveKarsUtf8`).
- Fixed missing digit `'8'` and bitwise `&` bug in Avro Phonetic number parsing; isolated mutable session state into thread-safe `AvroSession`.
- Replaced `boost::wregex` in National/Probhat layouts with zero-dependency C++23 cluster matching supporting 3+ consonant conjuncts under Traditional kar ordering.
- Fixed Khipro MIM parser handling for `?` character literals (`?্`), relative deletes/moves (`@-`, `@-2`, `@-3`, `@-4`, `@-5`), quoted `\"` / `\\` escapes, and `(cond (1 ...))` default branches.
- Eliminated `System32`/`SysWOW64` DLL deployment in favor of `{app}` installation with safe 64-bit `regsvr32` rollback.
- Fixed `<initguid.h>` header inclusion and UTF-8 `%APPDATA%` filesystem path resolution for non-ASCII Windows user profiles.
### On-screen keyboard input repair (2026-12-11)
- Preserve the external target editor and its focused child control before opening the tray popup and OSK.
- Restore the original editor focus before each virtual-key injection while keeping the OSK window topmost and non-activating.
- Check the complete `SendInput` result for regular keys and Caps Lock; emit diagnostics instead of silently ignoring injection failures.
- Route a second-instance `Suborno.exe --osk` request to the existing tray process rather than redirecting it to Settings.
- Add a Windows end-to-end regression that mouse-clicks A, M, I and Space on the actual installed OSK and verifies `আমি ` appears in the previously focused TSF-enabled Rich Edit control.
- GitHub Actions run #114 passed this OSK regression together with the Windows installer/TSF tests and Linux C++23 verification (31/31).

### Windows input-switcher simplification (2026-12-11)
- Register exactly one TSF profile named `Suborno IME` under the existing English (United States) input language.
- Keep Borno, Avro, Khipro, National and Probhat as internal application layouts selected from the Suborno tray/Language Bar menu or in-app shortcut; do not expose them as independent Windows keyboards.
- On registration/upgrade, unregister the four legacy layout-specific TSF profile GUIDs; on uninstall, remove both the new profile and any legacy profiles.
- Add a dedicated one-time migration marker so users upgrading from the old five-profile build get the single Suborno profile activated once; later Windows keyboard choices are respected.
- Verify all five internal layout conversions under one unchanged active Suborno profile. GitHub Actions run #108 passed the Windows install/profile/typing/uninstall end-to-end test and Linux C++23 suite (31/31).
- Verify in Windows integration tests that only one Suborno profile is registered and remains active while all five internal layout conversions succeed.

### Additional Windows usability and verification (2026-12-11)
- Automatically enable and activate Borno Phonetic for the current Windows user's desktop session on the first normal Suborno launch. The one-time marker preserves the user's later Windows input-profile choices; manual `Win + Space` selection remains available.
- Add a separate-process TSF verification mode and gate Windows CI on the first-launch active-profile result.
- Make `Suborno.exe --quit` wait for the original tray-host process to exit, with a bounded timeout and an observable nonzero failure result.
- Make the installer post-install launch explicitly use the original interactive user's account.
- Add bounded installer/uninstaller waits, real tray-process lifecycle assertions, a per-user AppData file hash sentinel, and broader static checks against per-user installer paths.
- Record GitHub Actions run #92 as the latest successful Linux C++23 and Windows x64 build, install, five-layout TSF typing, first-launch activation, and uninstall validation.

### Additional Windows hardening (2026-12-10)
- Resolve TSF keyboard-disabled and empty-context compartments from the active `ITfContext`, and pass that context into key classification.
- Refresh shared settings in `OnTestKeyDown` before deciding whether TSF should eat a key; a cached registry last-write stamp detects external changes without reloading all settings on every keystroke.
- Add a Windows Rich Edit regression that changes `ImeEnabled` externally and verifies the very next key switches between raw ASCII and Bangla conversion.
- Stabilize Rich Edit TSF profile-switch smoke tests by establishing the text store and editor focus before activation; require the active profile and foreground focus to match before input.
- Cache the optional TSF diagnostics path so normal keyboard processing does not perform environment lookups or file I/O.
- Keep user-scoped autostart and preference operations in the user's application session. The elevated machine-wide installer/uninstaller no longer reads, writes, or deletes `HKCU` or per-user app data.
- Require release-tag versions to match the CMake and Inno Setup versions; run COM export, tray lifecycle, installer, five-layout TSF typing, uninstall, and per-user-state preservation checks before publishing a release.
- Harden autocorrect JSON and UTF-8 parsing against invalid escapes, control characters, surrogate errors, malformed UTF-8, trailing data, and oversized inputs; preserve the last known-good dictionary when a reload is rejected.
- Bound Khipro MIM parser input and nesting, reject unmatched closing tokens and unsupported escapes, and add malformed-input tests to prevent parser hangs.
- Build replacement Khipro maps in a staging engine and preserve the last known-good layout if a new MIM spec fails validation.
- Make SyncType clipboard feedback and allocation ownership accurate; add safe GDI cleanup when `SetWindowRgn`, buffered DC/bitmap allocation, or candidate-popup buffering fails.
