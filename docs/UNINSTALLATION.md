# Uninstalling Suborno IME

## Interactive Uninstall

1. Open **Windows Settings -> Apps -> Installed apps** (or Start Menu -> **Uninstall Suborno**).
2. Confirm removal. The uninstaller will:
   - Gracefully close running `Suborno.exe --quit`.
   - Unregister the currently installed version-specific TSF DLL's COM CLSID, TSF Language Profiles, and TSF Categories (`regsvr32 /u /s`).
   - Remove `C:\\Program Files\\Suborno` and all versioned TSF DLLs. If a text application still has the TSF DLL mapped, Windows queues that DLL for deletion at the next restart instead of leaving an untracked orphan.
   - Remove `HKCU\...\Run\SubornoIME` autostart value (if set) and Start Menu / Desktop shortcuts.
   - Remove `C:\Program Files\Suborno`.
   - Ask whether to remove saved user preferences (`HKCU\Software\Suborno`) and `%APPDATA%\Suborno` custom files (**No** is selected by default to preserve settings).

## Silent Uninstall

Preserve user settings and custom dictionaries (default). When a TSF DLL is still loaded by another process, Windows removes the queued file on restart; `/NORESTART` suppresses automatic restarting but does not cancel the queued deletion:

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

Also purge `HKCU\Software\Suborno` and `%APPDATA%\Suborno`:

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /PURGEUSERDATA
```

## Manual Cleanup Fallback (Only If Installer Was Interrupted)

Run in an **Elevated (Administrator) Command Prompt**:

```bat
"C:\Program Files\Suborno\Suborno.exe" --quit
regsvr32 /u "C:\Program Files\Suborno\SubornoTSF.dll"
```
