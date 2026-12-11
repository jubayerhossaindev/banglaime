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
   - Verifies the `HKCR64` COM `InProcServer32` path and confirms that none of the five Suborno LanguageProfile GUIDs remain under `HKLM64\\SOFTWARE\\Microsoft\\CTF\\TIP`.
   - If the COM path is missing, retries 64-bit `regsvr32.exe /s \"{app}\\SubornoTSF.dll\"`; `DllRegisterServer` removes all old Suborno profiles and never registers a Windows keyboard.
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
