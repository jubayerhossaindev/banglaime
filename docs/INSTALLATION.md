# Installing Suborno IME (Windows 10/11 x64)

## Windows prerequisite

Suborno registers its five TSF profiles under the existing **English (United States)** language only (`en-US`, LANGID `0x0409`). Before installation, Setup verifies that the current Windows user has the `en-US` language entry and the standard US keyboard input method (`0409:00000409`).

If either prerequisite is missing, interactive Setup displays instructions and stops. Silent Setup also stops with a non-zero result. Setup does not add a language, install a Bengali language pack, or change the Windows display language. Add **English (United States)** and the **US keyboard** under **Settings → Time & language → Language & region**, then run Setup again.

## Standard installation

1. Verify the SHA-256 checksum supplied with the release:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Run `Suborno-Setup-x64.exe`. UAC requests administrator privileges so the native 64-bit TSF/COM component can be registered machine-wide.
3. Accept the **GNU GPL v3.0 or later** license.
4. Optionally select **Create Desktop shortcut**.
5. Complete Setup. It installs `Suborno.exe`, the versioned TSF server (currently `SubornoTSF-1.0.8.dll`), the native cleanup helper, required assets, and verifies all five TSF profiles under the existing English (US) language.

No files are copied to `System32` or `SysWOW64`. The MSVC runtime is statically linked; a separate Visual C++ Redistributable installer is not required.

## Select a keyboard layout and type

Suborno provides five layouts: **Borno Phonetic**, **Avro Phonetic**, **Khipro**, **National (Jatiyo)**, and **Probhat**.

- Select the layout directly from the Suborno **Top Bar**.
- If the Top Bar is hidden, right-click the Suborno tray icon and use **Keyboard Layout**.
- The Suborno Language Bar item also exposes the five layout choices when the Windows Language Bar is enabled.
- Press **`Ctrl + Alt + B`** to toggle Bangla typing and English passthrough.

You do not need to use `Win + Space` to switch layouts. Layout selection is handled by Suborno's Top Bar, tray menu, or Suborno Language Bar item. All five TSF profiles remain under the existing English (US) language (`0x0409`); no Bengali Windows language pack is installed.

## Silent installation

```bat
Suborno-Setup-x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="C:\Temp\suborno-install.log"
```

Common Inno Setup switches:

- `/SILENT` — Progress window only, no wizard prompts.
- `/VERYSILENT` — Completely headless installation.
- `/TASKS="desktopicon"` — Create the optional desktop shortcut.
- `/DIR="D:\Apps\Suborno"` — Use a custom installation path.
- `/LOG="path\to\install.log"` — Write a detailed installation log.

## Upgrade and user-data behavior

- The installer uses a stable AppId for in-place upgrades.
- The versioned TSF server filename prevents an older, mapped DLL from being overwritten in place.
- During an in-place upgrade, the native cleanup helper uses Windows Restart Manager and fails closed if a Suborno TSF DLL is still in use; close the text applications and retry. It never force-closes unrelated applications. During uninstall, COM/TSF registrations are removed first; if a Windows TSF host still maps the versioned DLL, Inno Setup safely schedules that DLL for deletion at the next Windows restart.
- Setup verifies the registered COM server and all five TSF profiles after installation.
- User preferences in `HKCU\Software\Suborno` and custom files in `%APPDATA%\Suborno` are preserved. On uninstall, the uninstaller removes the `SubornoIME` Run value only when it exactly matches this installation's `Suborno.exe --tray` command; a value for another installation or unrelated startup program is preserved.
- The installer reads the current user's language list only to verify the required English (US) prerequisite.

See [Uninstallation](UNINSTALLATION.md) for removal and optional manual cleanup of user data.
