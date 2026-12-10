# Installing Suborno IME (Windows 10/11 x64)

## Standard Interactive Installation

1. Verify the SHA-256 hash of `Suborno-Setup-x64.exe` against the release checksum:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Run `Suborno-Setup-x64.exe` (UAC will prompt for Administrator privileges so `SubornoTSF.dll` can be registered per-machine in COM/TSF).
3. Accept the **GNU GPL v3.0 or later** license.
4. Choose optional tasks:
   - Create Desktop shortcut
   - Start `Suborno.exe --tray` automatically with Windows (`HKCU\...\Run`)
5. Complete installation. Suborno installs cleanly into `C:\Program Files\Suborno` (no files copied to `System32` or `SysWOW64`), registers `SubornoTSF.dll` via 64-bit `regsvr32`, verifies TSF registry entries, and optionally launches the tray helper.

## Silent Enterprise / Scripted Installation

```bat
Suborno-Setup-x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="C:\Temp\suborno-install.log"
```

Common Inno Setup switches:
- `/SILENT` — Progress window only, no wizard prompts.
- `/VERYSILENT` — Completely headless installation.
- `/TASKS="desktopicon"` — Create the optional Desktop shortcut.
- `/DIR="D:\Apps\Suborno"` — Custom 64-bit install path.
- `/LOG="path\to\install.log"` — Detailed troubleshooting log.

## Activating in Windows Language Bar

Suborno registers its five TSF profiles under **English (United States)** (`0x0409`). You do not need to add or install a separate Bengali Windows language pack, and your Windows display language remains unchanged.

After installation:
- Open **Suborno Settings → General → Start with Windows** to enable or disable startup for the current Windows account. The elevated machine-wide installer does not write to `HKCU`.
- Press **`Win + Space`** and choose **Suborno - Borno Phonetic**, **Suborno - Avro Phonetic**, or another Suborno layout under the existing English (United States) input language.
- Press **`Ctrl + Alt + B`** in any text field to toggle Bangla typing vs. English passthrough.
- Right-click the **Suborno** Language Bar icon or the System Tray icon to switch between **Borno Phonetic**, **Avro Phonetic**, **Khipro**, **National (Jatiyo)**, and **Probhat**.

## Upgrade Behavior

- Uses a fixed `AppId` (`{{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}`) for seamless in-place upgrades.
- Gracefully terminates any running `Suborno.exe` (`--quit`) before updating binaries.
- Blocks silent downgrades if a newer installed version is detected.
- Preserves `%APPDATA%\Suborno` overrides and `HKCU\Software\Suborno` preferences across upgrades.
