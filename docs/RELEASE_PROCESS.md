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
4. Authenticode signing is a required production-release gate:
   - Sign `dist\staging-x64\Suborno.exe` and `dist\staging-x64\SubornoTSF.dll` before `ISCC.exe`, then sign `dist\installer\Suborno-Setup-x64.exe` with `signtool.exe`.
   - Verify the publisher certificate chain and timestamp on all three files with `signtool verify /pa /all`. Do not publish a production release while signing is unavailable.
5. Run clean VM smoke tests on Windows 10 and Windows 11 x64:
   - Interactive install & launch tray host
   - Silent install (`/VERYSILENT /SUPPRESSMSGBOXES /NORESTART`), correct COM helper path, absence of all five Suborno TSF profiles, absence of the Suborno keyboard category, and silent uninstall.
   - Confirm the Windows input switcher contains only the user's pre-existing Windows keyboard layouts (for example, English (United States) — US keyboard) and does not add a Suborno entry.
   - Verify the native app shell and settings UI launch correctly without activating or registering a Windows input profile.
   - In-place upgrade over a previous version and installer registration-failure rollback.
   - Verify user settings and files are preserved by elevated install/uninstall; do not write or purge `HKCU` from machine-wide setup code.
6. Tag release (`v1.0.0`) and publish `Suborno-Setup-x64.exe` + `SHA256SUMS.txt`.
