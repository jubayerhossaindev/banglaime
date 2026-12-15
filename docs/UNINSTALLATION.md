# Uninstalling Suborno IME

## Interactive uninstall

1. Open **Windows Settings → Apps → Installed apps** or select **Uninstall Suborno** from the Start menu.
2. Confirm removal.
3. The uninstaller uses the native cleanup helper and Windows Restart Manager to release Suborno-owned processes and TSF DLLs, unregisters the Suborno COM server and all five TSF profiles under English (US) `0x0409`, and removes the application files and shortcuts.
4. If Windows cannot release a Suborno DLL, uninstallation stops safely. Close text applications that are using Suborno and retry. The uninstaller does not schedule the TSF DLL for deletion at reboot.

## Silent uninstall

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="%TEMP%\suborno-uninstall.log"
```

Use the actual installation directory if you selected a custom path.

## Per-user data and startup settings

The elevated machine-wide uninstaller preserves `HKCU\Software\Suborno` preferences and `%APPDATA%\Suborno` dictionaries/custom files. It removes the per-user `SubornoIME` Run value only when its command exactly matches the current installation's `Suborno.exe --tray` path. If the value points to a different installation or custom command, it is preserved. All unrelated Run values remain untouched.

If uninstall logged a warning because the matching startup value could not be deleted, or if a value points to an old installation path, inspect it from the same Windows user account before removing it:

```bat
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v SubornoIME /f
```

To deliberately remove saved settings and custom files as well, run these commands from that user account:

```bat
reg delete "HKCU\Software\Suborno" /f
rmdir /s /q "%APPDATA%\Suborno"
```

Do not run the last two commands if you want to keep your preferences or custom files.

## Manual recovery after an interrupted uninstall

Use an **Elevated (Administrator) Command Prompt**, substituting the installation directory if it is not `C:\Program Files\Suborno`:

```bat
"C:\Program Files\Suborno\Suborno.exe" --quit
"C:\Program Files\Suborno\SubornoTsfCleanup.exe" "C:\Program Files\Suborno" --silent
regsvr32 /u "C:\Program Files\Suborno\SubornoTSF-1.0.8.dll"
"C:\Program Files\Suborno\SubornoTsfCleanup.exe" "C:\Program Files\Suborno" --delete-dlls
```

The versioned TSF DLL name changes with the application release. Confirm the installed filename before running the manual `regsvr32` command.
