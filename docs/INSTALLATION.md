# Installing Suborno IME (Windows 10/11 x64)

## No Windows language prerequisite

Suborno registers its five TSF profiles under the built-in **English (United States)** identity (LANGID `0x0409`) with the standard US keyboard table as substitute layout. The user does **not** need an `en-US` entry or the US keyboard in their Windows language list: profile registration is machine-wide and activation does not depend on the current input language. Setup never adds a language, installs a Bengali language pack, or changes the Windows display language or the user's language/keyboard configuration.

## Standard installation

1. Verify the SHA-256 checksum supplied with the release:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Run `Suborno-Setup-x64.exe`. UAC requests administrator privileges so the native 64-bit TSF/COM component can be registered machine-wide.
3. Accept the **GNU GPL v3.0 or later** license.
4. Optionally select **Create Desktop shortcut**.
5. Complete Setup. It installs `Suborno.exe`, the versioned TSF server (currently `SubornoTSF-1.0.8.dll`), the native cleanup helper, required assets, and verifies all five TSF profiles under the English (US) identity (`0x0409`).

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
- During an in-place upgrade, the native cleanup helper uses Windows Restart Manager and fails closed if a Suborno TSF DLL is still in use; close the text applications and retry. It never force-closes unrelated applications. During uninstall, COM/TSF registrations are removed first; if a Windows TSF host still maps the versioned DLL, the native helper renames it to a unique `*.dll.delete-<random>` name and deletes it immediately or queues only that unique name for deletion at the next restart. The original DLL name is free at once, so Suborno can be reinstalled without restarting Windows. If an older version left a restart-delete entry for the original DLL name, setup detects it and asks for one restart before installing. See [Uninstallation](UNINSTALLATION.md).
- Setup verifies the registered COM server and all five TSF profiles after installation.
- User preferences in `HKCU\Software\Suborno` and custom files in `%APPDATA%\Suborno` are preserved. On uninstall, the uninstaller removes the `SubornoIME` Run value only when it exactly matches this installation's `Suborno.exe --tray` command; a value for another installation or unrelated startup program is preserved.
- The installer does not read or modify the current user's language list or keyboard configuration.

See [Uninstallation](UNINSTALLATION.md) for removal and optional manual cleanup of user data.
