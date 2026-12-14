# Installing Suborno IME (Windows 10/11 x64)

## Required Windows Input Language

The installer requires **English (United States)** (`en-US`) and the standard US keyboard input method (`0409:00000409`) in the current user's language list. Suborno does not register Windows language profiles.

If either prerequisite is missing, interactive setup displays instructions and stops. Silent setup also stops with a non-zero result; it does not silently modify the user's language settings. Add **English (United States)** and the **US keyboard** under **Settings → Time & language → Language & region**, then run setup again. Changing the Windows display language is not required, and Suborno does not add Bengali (Bangladesh) or install a Bengali language pack.

## Standard Interactive Installation

1. Verify the SHA-256 hash of `Suborno-Setup-x64.exe` against the release checksum:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Run `Suborno-Setup-x64.exe` (UAC is required for the installer and bundled font installation).
3. Accept the **GNU GPL v3.0 or later** license.
4. Optionally select **Create Desktop shortcut**.
5. Complete installation. The installer removes any legacy Suborno TSF registrations and verifies that no Suborno Windows input profiles remain. No files are copied to `System32` or `SysWOW64`.

Autostart is a per-user preference. After launching Suborno, open **Settings → General → Start with Windows**. The native application creates its own current-user Run entry; the elevated machine-wide installer does not modify another user's profile.

## Silent Enterprise / Scripted Installation

```bat
Suborno-Setup-x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="C:\Temp\suborno-install.log"
```

Common Inno Setup switches:
- `/SILENT` — Progress window only, no wizard prompts.
- `/VERYSILENT` — Completely headless installation.
- `/TASKS="desktopicon"` — Create the optional desktop shortcut.
- `/DIR="D:\Apps\Suborno"` — Custom 64-bit install path.
- `/LOG="path\to\install.log"` — Detailed troubleshooting log.

Configure autostart in **Suborno Settings → General → Start with Windows**. The installer does not add or remove per-user startup entries.

## Selecting a layout

Keep the Suborno host running in the system tray. Select Borno Phonetic, Avro Phonetic, Khipro, National, or Probhat from Suborno's Top Bar. Its global low-level keyboard hook converts keystrokes to Unicode in regular desktop applications; the built-in US keyboard table is used for physical-key translation. This does not add a Windows input profile or a Suborno language-bar item.

The IME toggle shortcut is configurable in Suborno Settings (default: **F10**). Windows controls its own taskbar input indicator; Suborno does not create one, but cannot hide an indicator shown by Windows because of other input methods or taskbar settings. Elevated applications and secure-desktop surfaces are not covered by the regular desktop typing guarantee.

## Upgrade and uninstall behavior

- Uses a fixed `AppId` (`{{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}`) for in-place upgrades.
- Uses Windows Restart Manager to close processes holding the installed `Suborno.exe` or `SubornoTSF.dll` before replacing files. This is based on the files in use, not a hard-coded default install path, so custom installation directories are supported.
- The installer does not automatically restart the tray host after an upgrade; launch Suborno again after setup completes.
- Blocks silent downgrades if a newer installed version is detected.
- Preserves `%APPDATA%\Suborno` overrides and `HKCU\Software\Suborno` preferences across upgrades and uninstall.

User data is never deleted by the elevated machine-wide uninstaller. To deliberately remove it, close Suborno and run these commands from the affected Windows user account:

```bat
reg delete "HKCU\Software\Suborno" /f
rmdir /s /q "%APPDATA%\Suborno"
```
