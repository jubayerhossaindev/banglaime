# Installing Suborno IME (Windows 10/11 x64)

## No Windows language prerequisite

Suborno registers exactly one TSF profile, `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`, under the **Bangla (Bangladesh)** identity (LANGID `0x0845`) with the standard US keyboard table as substitute layout. The active layout is not a TSF profile choice: it is the `CurrentLayout` DWORD under `HKCU\Software\Suborno`, selected from the Top Bar or tray menu. The legacy per-layout profile GUIDs (`...E502`-`...E505`) are not registered any more; upgrade and uninstall remove them if an older version left them behind. The user does **not** need an `en-US` entry or the US keyboard in their Windows language list: profile registration is machine-wide and activation does not depend on the current input language. Setup installs no Bengali language pack and does not change the Windows display language. Windows may show a Bangla (Bangladesh) input entry for the profile; uninstall removes it and restores English. Why 0x0845: proven on a real Windows 10 PC (2026-12-23) that under 0x0409 CUAS apps (Notepad/WordPad) never dispatched keys to the Suborno sink, while 0x0845 types Bangla with callback; stale 0x0409 registrations from older builds are removed on upgrade/uninstall.

## Standard installation

1. Verify the SHA-256 checksum supplied with the release:

   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```

2. Run `Suborno-Setup-x64.exe`. UAC requests administrator privileges so the native 64-bit TSF/COM component can be registered machine-wide.
3. Accept the **GNU GPL v3.0 or later** license.
4. Optionally select **Create Desktop shortcut**.
5. Complete Setup. It installs `Suborno.exe`, the TSF server (`SubornoIME.dll`), the native cleanup helper, required assets, and verifies the single TSF profile under the Bangla (Bangladesh) identity (`0x0845`) and that no legacy per-layout profile GUID remains.

No files are copied to `System32` or `SysWOW64`. The MSVC runtime is statically linked; a separate Visual C++ Redistributable installer is not required.

## Select a keyboard layout and type

Suborno provides four layouts: **Avro Phonetic**, **Khipro**, **National (Jatiyo)**, and **Probhat**.

- Select the layout directly from the Suborno **Top Bar**.
- If the Top Bar is hidden, right-click the Suborno tray icon and use **Keyboard Layout**.
- Hiding the Windows language bar / input indicator is **optional and off by default**: install leaves it unchanged. The Settings checkbox (with an easy-Bangla warning that it affects all languages) applies the legacy bar ON with `ShowStatus=3` (Hidden); previous values are saved once and restored on untick/uninstall. Taskbar-indicator disappearance is not guaranteed and needs real-PC visual proof; the adjacent Taskbar settings button opens the safest Windows Input Indicator switch.
- Press **`Ctrl + Alt + B`** to toggle Bangla typing and English passthrough.

You do not need to use `Win + Space` to switch layouts (it cycles input methods; Suborno is a single entry). Layout selection is handled by Suborno's Top Bar or tray menu and stored in the registry. The single Suborno profile remains under the Bangla (Bangladesh) language (`0x0845`); no Bengali Windows language pack is installed. If Windows per-app input ("Let me use a different input method for each app window") is enabled, a newly focused app would otherwise start on the default input method; when Bangla mode is on, Suborno activates its single profile in the app that comes to the foreground, with the layout taken from the registry, so Bangla typing follows the user without re-selecting a layout per app.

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
- Setup verifies the registered COM server and the single TSF profile after installation, and removes legacy per-layout profile GUIDs (`...E502`-`...E505`) left by older versions.
- User preferences in `HKCU\Software\Suborno` and custom files in `%APPDATA%\Suborno` are preserved. On uninstall, the uninstaller removes the `SubornoIME` Run value only when it exactly matches this installation's `Suborno.exe --tray` command; a value for another installation or unrelated startup program is preserved.
- The installer does not read or modify the current user's language list or keyboard configuration.

See [Uninstallation](UNINSTALLATION.md) for removal and optional manual cleanup of user data.
