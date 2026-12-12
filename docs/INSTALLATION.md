# Installing Suborno IME (Windows 10/11 x64)

## Required Windows Input Language

Suborno registers its five TSF profiles under **English (United States)** only (`en-US`, LANGID `0x0409`). Before setup starts, the installer verifies that the current Windows user language list contains `en-US` and that the standard US keyboard input method (`0409:00000409`) is configured for it.

If either prerequisite is missing, interactive setup displays instructions and stops. Silent setup also stops with a non-zero result; it does not silently modify the user's language settings. Add **English (United States)** and the **US keyboard** under **Settings → Time & language → Language & region**, then run setup again. Changing the Windows display language is not required, and Suborno does not add Bengali (Bangladesh) or install a Bengali language pack.

## Standard Interactive Installation

1. Verify the SHA-256 hash of `Suborno-Setup-x64.exe` against the release checksum:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Run `Suborno-Setup-x64.exe` (UAC will prompt for Administrator privileges so `SubornoTSF-1.0.8.dll` can be registered per-machine in COM/TSF).
3. Accept the **GNU GPL v3.0 or later** license.
4. Optionally select **Create Desktop shortcut**.
5. Complete installation. Suborno registers its native TSF component and verifies all five Suborno input profiles under the existing English (United States) language. No files are copied to `System32` or `SysWOW64`.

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

## Activating in Windows Language Bar

Suborno registers five independent TSF profiles under the existing **English (United States)** language (`0x0409`): Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat. These are Suborno input methods attached to the existing English language, not additional Windows languages. Suborno does not add Bengali (Bangladesh) to Windows Language Settings or install a Bengali language pack. The built-in US keyboard layout is used for physical-key translation.

After installation:
- Press **`Win + Space`** and select the Suborno layout you want under the existing **English (United States)** language.
- Choose the same five layouts from the Suborno tray menu or Language Bar menu.
- Press **`Ctrl + Alt + B`** in any text field to toggle Bangla typing vs. English passthrough.
- Press **`Ctrl + Alt + B`** in any text field to toggle Bangla typing vs. English passthrough.
- Right-click the **Suborno** Language Bar icon or the System Tray icon to switch between **Borno Phonetic**, **Avro Phonetic**, **Khipro**, **National (Jatiyo)**, and **Probhat**.

## Upgrade and uninstall behavior

- Uses a fixed `AppId` (`{{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}`) for in-place upgrades.
- Installs the TSF server under a version-specific filename (for example, `SubornoTSF-1.0.8.dll`) and registers that exact path in COM/TSF. A DLL already loaded by Notepad, a browser, or another text application therefore does not block the next version from installing.
- Attempts to delete previous `SubornoTSF*.dll` files immediately. When Windows still has an old DLL mapped, the installer schedules its deletion for the next restart; the new version is available immediately and does not require a restart to start typing.
- Uses Windows Restart Manager for the executable and current versioned DLL being installed; it does not terminate text applications merely because they still hold an older DLL.
- The installer does not automatically restart the tray host after an upgrade; launch Suborno again after setup completes.
- Blocks silent downgrades if a newer installed version is detected.
- Preserves `%APPDATA%\Suborno` overrides and `HKCU\Software\Suborno` preferences across upgrades and uninstall.

User data is never deleted by the elevated machine-wide uninstaller. To deliberately remove it, close Suborno and run these commands from the affected Windows user account:

```bat
reg delete "HKCU\Software\Suborno" /f
rmdir /s /q "%APPDATA%\Suborno"
```
