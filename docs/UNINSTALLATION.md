# Uninstalling Suborno IME

## Interactive Uninstall

1. Open **Windows Settings → Apps → Installed apps** (or Start Menu → **Uninstall Suborno**).
2. Confirm removal. The uninstaller will:
   - Gracefully close a running `Suborno.exe`.
   - Unregister `SubornoTSF.dll` COM CLSID, TSF Language Profiles, and TSF Categories.
   - Remove Start Menu / Desktop shortcuts and machine-wide application files.
   - Preserve `HKCU\Software\Suborno`, `%APPDATA%\Suborno`, and per-user startup state.

The installer is machine-wide and elevated. The uninstaller intentionally does not read, write, or delete per-user registry keys or files: when UAC is supplied with another administrator account, `HKCU` and `%APPDATA%` refer to that administrator, not necessarily the account that uses Suborno. This prevents accidentally changing or deleting another account's data.

Before uninstalling, disable **Suborno Settings → General → Start with Windows** in the Windows account that uses Suborno. This removes that account's startup entry safely.

## Silent Uninstall

Preserve user settings and custom dictionaries (always):

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

The uninstaller intentionally does not accept `/PURGEUSERDATA`. An elevated uninstaller cannot reliably identify the original Windows account when alternate administrator credentials were supplied.

## Optional Per-User Data Cleanup

After uninstalling, run these commands in a **non-elevated Command Prompt opened under the same Windows account that used Suborno**:

```bat
reg delete "HKCU\Software\Suborno" /f
rmdir /s /q "%APPDATA%\Suborno"
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "SubornoIME" /f
```

A message that the startup value does not exist is harmless.

## Manual Cleanup Fallback (Only If Installer Was Interrupted)

Run in an **Elevated (Administrator) Command Prompt**:

```bat
"%ProgramFiles%\Suborno\Suborno.exe" --quit
regsvr32 /u "%ProgramFiles%\Suborno\SubornoTSF.dll"
```
