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

The elevated machine-wide uninstaller does not delete `HKCU\Software\Suborno` preferences or `%APPDATA%\Suborno` dictionaries and custom files. It also does not modify the per-user `SubornoIME` startup value. These settings remain owned by the signed-in user session.

If you want to remove the stale startup entry after uninstalling, run this from the same Windows user account:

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
