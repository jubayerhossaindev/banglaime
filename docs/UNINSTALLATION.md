# Uninstalling Suborno IME

## Interactive uninstall

1. Open **Windows Settings → Apps → Installed apps** or select **Uninstall Suborno** from the Start menu.
2. Confirm removal.
3. The uninstaller closes only Suborno's own tray host by running `Suborno.exe --quit`, unregisters the Suborno COM server and all five TSF profiles under English (US) `0x0409`, removes the matching startup entry, and removes the application files and shortcuts. It does not force-close Explorer, Windows Terminal, or other text applications.
4. Windows TSF hosts can keep an already-loaded versioned DLL mapped after COM/profile unregistration. In that case Inno Setup queues `SubornoTSF-1.0.8.dll` for deletion at the next Windows restart. This is expected: the uninstaller completes successfully, application binaries and registrations are removed, and the DLL is deleted when Windows processes the pending rename/delete operation. `/NORESTART` prevents an automatic reboot; it does not cancel the queued deletion.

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
