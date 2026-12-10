# Inno Setup Packaging Specification (`suborno_installer.iss`)

Suborno IME uses **Inno Setup 6** (`ISCC.exe`) as its official packaging and distribution toolchain via `installer/windows/suborno_installer.iss`.

## Output Artifact

- Filename: `dist\installer\Suborno-Setup-x64.exe`
- Compression: `lzma2/ultra64`, `SolidCompression=yes`
- Target Architecture: `ArchitecturesAllowed=x64compatible`, `ArchitecturesInstallIn64BitMode=x64compatible`
- Minimum OS: Windows 10 1809 (`MinVersion=10.0.17763`)
- Default Directory: `{autopf64}\Suborno` (`C:\Program Files\Suborno`)

## Packaged Files (Release Staging Only)

| Source (from `dist\staging-x64\`) | Destination | Flags |
| --- | --- | --- |
| `Suborno.exe` | `{app}\Suborno.exe` | `ignoreversion restartreplace` |
| `SubornoTSF.dll` | `{app}\SubornoTSF.dll` | `ignoreversion restartreplace regserver 64bit` |
| `LICENSE.md` | `{app}\LICENSE.md` | `ignoreversion` |
| `assets\dictionaries\ac.json` | `{app}\assets\dictionaries\ac.json` | `ignoreversion` |
| `assets\layouts\bn-khipro.mim` | `{app}\assets\layouts\bn-khipro.mim` | `ignoreversion` |
| `assets\icons\*` | `{app}\assets\icons\*` | `ignoreversion recursesubdirs` |

No `.pdb` debug symbols, build folders, source files, or `System32`/`SysWOW64` DLL copies are included.

## Installer & Uninstaller Lifecycle (`[Code]`)

1. **`InitializeSetup`**:
   - Reads `HKLM64\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}_is1\DisplayVersion`.
   - Compares semantic versions (`CompareVersions`); blocks silent downgrades and prompts before interactive downgrades.
   - Executes existing `{autopf64}\Suborno\Suborno.exe --quit` so locked tray processes exit cleanly prior to file replacement.
2. **`CurStepChanged(ssPostInstall)`**:
   - Verifies both `HKCR64\CLSID\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}\InProcServer32` and `HKLM64\SOFTWARE\Microsoft\CTF\TIP\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}\LanguageProfile\0x00000409\{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`.
   - If missing, retries 64-bit `regsvr32.exe /s "{app}\SubornoTSF.dll"`.
   - If verification still fails, calls `RollbackRegistration()` (`regsvr32 /u /s`) and aborts cleanly.
3. **`[UninstallRun]`**:
   - Sends `Suborno.exe --quit` before Inno's built-in `unins000` DLL unregistration (`regserver`).
   - Does not read, write, or delete `HKCU` or `{userappdata}`. User preferences, custom dictionaries, and autostart are managed by Suborno in the user's own session. Elevated machine-wide setup code must not modify another user's profile.

## Command-Line Compilation

```bat
scripts\build_installer.bat
```

Or invoke `ISCC.exe` directly after `scripts\build_windows.bat`:

```bat
"%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" /DStagingDir="..\..\dist\staging-x64" /DOutputDir="..\..\dist\installer" "installer\windows\suborno_installer.iss"
```
