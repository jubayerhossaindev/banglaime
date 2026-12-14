# Installing Suborno IME (Windows 10/11 x64)

## Windows TSF Input Profile

Suborno follows BornoTSF's Bengali profile identity: all five layouts register under **Bangla (Bangladesh)** LANGID `0x0845`. Each profile uses the existing built-in English (US) keyboard layout `00000409` as its substitute keyboard. This does not create an English (`0x0409`) TSF profile.

The installer does not require English (US) to be present in the user's preferred-language list, does not add or remove language-list entries, and does not install a Bengali language pack. The current Windows user input-language list must contain **Bangla (Bangladesh)** (`bn-BD`), and the user must select **Bangla (Bangladesh) → Suborno** in the Windows input selector for the TSF text service to receive keystrokes. Windows' built-in Bangla input locale is listed as `0845:00000445`; Suborno's own profile substitute is the built-in US keyboard `00000409`. The first is the Windows language/input-locale entry; the latter is the substitute keyboard mapping for the TSF profile.
 
To add the input locale when it is missing, use **Settings → Time & language → Language & region → Add a language → Bangla (Bangladesh)**, then select the Suborno profile from the input selector. This does not require changing the Windows display language. Suborno Setup itself makes no language-list or language-pack changes.

## Standard Interactive Installation

1. Verify the SHA-256 hash of `Suborno-Setup-x64.exe` against the release checksum:
   ```bat
   certutil -hashfile Suborno-Setup-x64.exe SHA256
   ```
2. Run `Suborno-Setup-x64.exe` (UAC will prompt for Administrator privileges so `SubornoTSF-1.0.8.dll` can be registered per-machine in COM/TSF).
3. Accept the **GNU GPL v3.0 or later** license.
4. Optionally select **Create Desktop shortcut**.
5. Complete installation. Suborno registers its native TSF component and verifies all five Suborno input profiles under Bangla (Bangladesh), LANGID `0x0845`, each with the built-in US keyboard as its substitute. No files are copied to `System32` or `SysWOW64`.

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

## Activating in the Windows Input Selector and Language Bar

Suborno registers five independent TSF profiles under **Bangla (Bangladesh)** (`0x0845`). The built-in English (US) keyboard (`00000409`) is the substitute layout used to interpret physical keystrokes.

After installation:
- Press **`Win + Space`** and select the registered **Bangla (Bangladesh) → Suborno** input profile.
- Once the Bengali TSF profile is active, use the Suborno Top Bar or its TSF Language Bar item to choose **Borno Phonetic**, **Avro Phonetic**, **Khipro**, **National (Jatiyo)**, or **Probhat**.
- Press **`Ctrl + Alt + B`** in a text field to toggle Bangla typing vs. English passthrough.
- Suborno does not force-switch an English (`0x0409`) input session into Bengali, and it does not register hidden English aliases. This preserves the BornoTSF profile identity and Windows TSF activation rules.
- Suborno's installer does not install a Bengali language pack, add a Windows preferred-language entry, or change the Windows display language.

## Upgrade and uninstall behavior

- Uses the fixed `AppId` (`{{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}`) for in-place upgrades.
- Installs the TSF server under a version-specific filename (for example, `SubornoTSF-1.0.8.dll`) and registers that exact path in COM/TSF.
- Before upgrading, closes the Suborno tray host. In an interactive setup, Windows Restart Manager requests normal shutdown of applications holding an old `SubornoTSF*.dll`; if an application does not release the DLL, the installer explains the remaining lock and asks before any force-close.
- Silent setup never sends shutdown/close requests to text applications and never force-closes them. If any application still maps a Suborno TSF DLL, setup returns an error without unregistering COM/TSF or deleting files; close those applications and retry.
- If a TSF DLL cannot be released and deleted immediately, setup stops; it never queues a DLL for deletion at restart.
- Unregisters the previous TSF profiles/categories and COM server before removing the previous versioned DLL. The new version is registered and verified during the same setup run.
- The installer does not automatically restart the tray host after an upgrade; launch Suborno again after setup completes.
- Blocks silent downgrades if a newer installed version is detected.
- Preserves `%APPDATA%\Suborno` and `HKCU\Software\Suborno` during an in-place upgrade.
- A full uninstall removes these user settings and dictionaries, the current-user startup value, TSF/COM registration, shortcuts created by setup, and all Suborno program files immediately. It does not preserve a user-data backup and does not require a Windows restart.
