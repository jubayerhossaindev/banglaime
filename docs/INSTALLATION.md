# Installing Suborno IME (Windows 10/11 x64)

## No Windows language prerequisite

Suborno registers exactly one TSF profile, `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`, under the **Bangla (Bangladesh)** identity (LANGID `0x0845`) with the standard US keyboard table as substitute layout. The active layout is not a TSF profile choice: it is the `CurrentLayout` DWORD under `HKCU\Software\Suborno`, selected from the Top Bar or tray menu. The legacy per-layout profile GUIDs (`...E502`-`...E505`) are not registered any more; upgrade and uninstall remove them if an older version left them behind. The user does **not** need an `en-US` entry or the US keyboard in their Windows language list: profile registration is machine-wide and activation does not depend on the current input language. Setup installs no Bengali language pack and does not change the Windows display language. Windows may show a Bangla (Bangladesh) input entry for the profile; uninstall removes it and restores English. Why 0x0845: proven on a real Windows 10 PC (2026-12-23) that under 0x0409 CUAS apps (Notepad/WordPad) never dispatched keys to the Suborno sink, while 0x0845 types Bangla with callback; stale 0x0409 registrations from older builds are removed on upgrade/uninstall.

## Standard installation

1. Verify the SHA-256 checksum supplied with the release:

   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```

2. Run `Suborno-Setup-x64.exe`. UAC requests administrator privileges so the native 64-bit TSF/COM component can be registered machine-wide.
3. Optionally select the desktop-icon checkbox on the Features screen.
4. Complete Setup. It installs `Suborno.exe`, the TSF server (`SubornoIME.dll`), the native cleanup helper, required assets, and verifies the single TSF profile under the Bangla (Bangladesh) identity (`0x0845`) and that no legacy per-layout profile GUID remains.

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
Suborno-Setup-x64.exe --silent --suppress-message-boxes --log="C:\Temp\suborno-install.log"
```

Documented native switches:

- `--silent` / `--quiet` — headless install or uninstall.
- `--suppress-message-boxes` — never show a dialog; failures still exit non-zero.
- `--desktop-icon` — create the optional desktop shortcut.
- `--install-dir="D:\Apps\Suborno"` — custom installation path. User-writable paths are refused.
- `--log="path\to\install.log"` — detailed setup log.
- `--verify-payload` — verify the embedded payload and exit.
- Legacy silent spellings (`/VERYSILENT`, `/DIR=`, `/LOG=`) are accepted by Suborno's own parser for compatibility; no external installer is invoked.

## Upgrade and user-data behavior

- The native installer uses a stable AppId for in-place upgrades and migrates the previous uninstall registration.
- The TSF DLL name stays `SubornoIME.dll`. Upgrade unregisters the old profile, renames old payload files aside to unique `.delete-*` names, copies and hash-verifies new files, registers and readback-verifies the single `0x0845` profile, then commits. It never closes user applications, blocks on a mapped DLL, or demands restart.
- Failure before commit rolls back renamed files, registry snapshots and the previous registration where possible.
- User preferences in `HKCU\Software\Suborno` and learned words/custom files in `%APPDATA%\Suborno` are preserved.
- Provisioning and `.sbd` association claim run in the original user's context; elevated machine work runs in the same setup executable's worker mode.

See [Uninstallation](UNINSTALLATION.md) for removal and optional manual cleanup of user data.
