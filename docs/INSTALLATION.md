# Installing Suborno IME (Windows 10/11 x64)

## Standard Interactive Installation

1. Verify the SHA-256 hash of `Suborno-Setup-x64.exe` against the release checksum:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Double-click `Suborno-Setup-x64.exe` and approve the normal UAC prompt for the machine-wide application installation.
3. Accept the **GNU GPL v3.0 or later** license.

> **Important:** Do not use Explorer's **Run as administrator** command with a different administrator account. Run the installer normally and approve its UAC prompt. The post-install launch uses the original interactive user's credentials when Windows provides them; launching Setup from an already elevated or alternate-account process cannot switch back to the original account.
4. Choose the optional Desktop shortcut.
5. Complete installation. Suborno installs cleanly into `C:\Program Files\Suborno` (no files copied to `System32` or `SysWOW64`). Its COM helper DLL is retained for legacy cleanup, but the installer does not register a Windows keyboard profile or keyboard category. The elevated installer does not write per-user settings or startup entries.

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

## Windows Input List (English Only)

Suborno intentionally does **not** register or enable a TSF language profile. The Windows input switcher (`Win + Space`) therefore remains limited to the keyboard layouts already installed in Windows—for example, **English (United States) — US keyboard**. It will not add an **English (United States) — Suborno IME** entry or a Bengali language pack.

This also means the Windows build does not receive or convert keystrokes in external applications through Suborno's TSF service. The portable C++23 Bangla engine and its layout regression tests remain in the repository, but are not exposed as a Windows input method in this configuration.

## Upgrade Behavior

- Uses a fixed `AppId` (`{{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}`) for seamless in-place upgrades.
- Gracefully terminates any running `Suborno.exe` (`--quit`) before updating binaries.
- Blocks silent downgrades if a newer installed version is detected.
- Preserves `%APPDATA%\Suborno` overrides and `HKCU\Software\Suborno` preferences across upgrades.
