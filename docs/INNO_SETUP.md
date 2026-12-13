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
| `assets\fonts\NotoSansBengali.ttf` | `{autofonts}` | FontInstall: Noto Sans Bengali; retained after uninstall |
| `assets\fonts\NotoSansBengali.ttf` | `{app}\assets\fonts\NotoSansBengali.ttf` | `ignoreversion` |
| `assets\fonts\OFL.txt` | `{app}\licenses\NotoSansBengali-OFL.txt` | `ignoreversion` |
| `assets\icons\*` | `{app}\assets\icons\*` | `ignoreversion recursesubdirs` |

No `.pdb` debug symbols, build folders, source files, or `System32`/`SysWOW64` DLL copies are included.

## Installer & Uninstaller Lifecycle (`[Code]`)

1. **`InitializeSetup`**:
   - Reads `HKLM64\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}_is1\DisplayVersion`.
   - Compares semantic versions (`CompareVersions`); blocks silent downgrades and prompts before interactive downgrades.
   - Checks installed version and blocks silent downgrades.
2. **Windows Restart Manager (`CloseApplications=yes`)**:
   - Inno Setup detects processes using the files being replaced, including `Suborno.exe` and `SubornoTSF.dll`.
   - Silent installations close those processes before file replacement; `RestartApplications=no` prevents the previous tray process from being restarted against the new binaries.
   - The payload does not use `restartreplace`: locked binaries must be closed by Restart Manager or installation fails cleanly. No reboot-deferred replacement is scheduled.
   - Automatic restart is explicitly disabled (`AlwaysRestart=no`, `RestartIfNeededByRun=no`).
   - Because the decision is based on the files in use, it works with the selected `{app}` directory, including custom paths. No nested installer-launched copy of `Suborno.exe` is required.
3. **`DllRegisterServer` during install/upgrade**:
   - Registers five Suborno TSF profiles only under Bangla (Bangladesh), LANGID `0x0845`, using stable profile GUIDs ...E501 through ...E505.
   - Assigns the built-in US keyboard HKL `00000409` as the substitute keyboard for each Bengali profile.
   - Registers Borno's TSF support categories, including `GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT`.
   - Does not register hidden `0x0409` profile aliases, modify the preferred-language list, or install a Bengali language pack.
4. **CurStepChanged(ssPostInstall)**:
   - Verifies the COM InProcServer32 path and all five Bangla (Bangladesh) TSF profile registry keys.
   - Fails installation verification if any required `0x0845` profile is missing or an unexpected `0x0409` alias root is present.
5. **[UninstallRun]**:
   - Sends Suborno.exe --quit and waits for the tray process to exit before Inno unregisters and removes the TSF DLL.
   - Unregisters the five profiles attached to Bangla (Bangladesh), `0x0845`, and their support categories.
   - Preserves per-user settings and custom dictionaries. The shared Noto Sans Bengali font intentionally remains installed.

Per-user autostart is configured by the native Settings UI. The machine-wide installer does not write to `HKCU`, avoiding cross-user profile corruption and the Inno Setup per-user-area compiler warning.

## Command-Line Compilation

```bat
scripts\build_installer.bat
```

Or invoke `ISCC.exe` directly after `scripts\build_windows.bat`:

```bat
"%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" /DStagingDir="..\..\dist\staging-x64" /DOutputDir="..\..\dist\installer" "installer\windows\suborno_installer.iss"
```
