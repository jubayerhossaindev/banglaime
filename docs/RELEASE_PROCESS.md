# Release Process

This document defines the release checklist for publishing **Suborno IME** (`Suborno-Setup-x64.exe`).

## Pre-Release Checklist

1. Update version constants consistently in:
   - `CMakeLists.txt` (`project(SubornoIME VERSION x.y.z ...)`)
   - `src/tsf/Define.h` (`SUBORNO_VERSION_*`)
   - `src/tsf/SubornoTSF.rc` & `src/app/SubornoApp.rc` (`FILEVERSION`, `PRODUCTVERSION`, `StringFileInfo`)
   - `installer/windows/suborno_installer.iss` (`MyAppVersion`, `MyAppVersionFull`) — **never** change `AppId`!
   - `CHANGELOG.md`
2. Confirm GPL-3.0-or-later compliance:
   - `LICENSE.md` present and accurate
   - Third-party attributions (`BornoTSF`, `cppAvroPhonetic`, `bn-khipro.mim`, `ac.json`) intact

## Build & Verification (Windows 10/11 x64)

1. Run full x64 Release compile, CTest suite, and staging:
   ```bat
   scripts\build_windows.bat
   ```
2. Build and hash the Inno Setup installer:
   ```bat
   scripts\build_installer.bat
   ```
3. Record the real SHA-256 checksum output by `certutil -hashfile dist\installer\Suborno-Setup-x64.exe SHA256` (never fabricate checksums).
4. Optional code signing (if Authenticode certificate is configured):
   - Sign `dist\staging-x64\Suborno.exe`, `dist\staging-x64\SubornoTSF.dll` prior to `ISCC.exe`, then sign `dist\installer\Suborno-Setup-x64.exe` with `signtool.exe`.
5. Run clean VM smoke tests on Windows 10 and Windows 11 x64:
   - Install 1.0.9 and verify the legacy TSF COM server and `LanguageProfile` tree are absent.
   - Upgrade an archived 1.0.8 install and verify old profiles are removed without changing Windows display language or user data.
   - Verify Top Bar Borno/Avro typing in desktop applications; inspect all five taskbar screenshots for any Windows input indicator.
   - Uninstall and verify no TSF registration remains and per-user settings/data are preserved.
6. Tag the release (`v1.0.9`) and publish `Suborno-Setup-x64.exe` with `SHA256SUMS.txt`.
