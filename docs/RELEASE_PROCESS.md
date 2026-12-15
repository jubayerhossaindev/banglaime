# Release Process

This document defines the release checklist for publishing **Suborno IME** (`Suborno-Setup-x64.exe`).

## Pre-Release Checklist

1. Update version constants consistently in:
   - `CMakeLists.txt` (`project(SubornoIME VERSION x.y.z ...)`)
   - `platform/windows/tsf/Define.h` (`SUBORNO_VERSION_*`)
   - `platform/windows/tsf/SubornoTSF.rc` & `apps/desktop/SubornoApp.rc` (`FILEVERSION`, `PRODUCTVERSION`, `StringFileInfo`)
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
   - Install the archived 1.0.2 package into a custom path, verify all five old TSF profile GUIDs, then upgrade that exact installation to 1.0.4 with Windows Restart Manager
   - Verify 1.0.4 binaries, one canonical TSF profile, absence of four legacy profiles, COM path migration and no requested OS restart
   - Uninstall 1.0.4; verify COM/TSF cleanup, removal of installed binaries and preservation of HKCU/AppData user data
   - Exactly one English (United States) Suborno TSF profile; verify all four legacy per-layout profile GUIDs are absent
   - Real typing for all five internal layouts through that single profile, and `Ctrl+Alt+B`
   - Uninstall with COM/TSF cleanup and per-user data preservation
6. Tag release (`v1.0.4`) and publish `Suborno-Setup-x64.exe` + `SHA256SUMS.txt`.
