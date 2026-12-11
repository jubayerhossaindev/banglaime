# Uninstalling Suborno IME

## Clean uninstall

1. Close applications that may be using Suborno's TSF service (Word, Notepad, browsers, File Explorer, etc.).
2. Open **Windows Settings → Apps → Installed apps** or Start Menu → **Uninstall Suborno**.
3. Approve UAC using the same Windows account that installed Suborno.
4. The uninstaller stops Suborno, unregisters its COM/TSF components, removes shortcuts and installed files, then removes the installing user's settings, startup entry, and `%APPDATA%\Suborno` learned data.

The installer stores an owner marker under the original interactive user's settings. Uninstall cleanup verifies that marker before deleting user data. If UAC is supplied credentials for a different administrator, cleanup must not touch that administrator's profile or another user's files. In that situation, sign in as the original user and use the manual commands below.

## Silent uninstall

Run from the same Windows account that installed Suborno:

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

## Manual cleanup when a different administrator account was used

Open a non-elevated Command Prompt as the original user:

```bat
reg delete "HKCU\Software\Suborno" /f
rmdir /s /q "%APPDATA%\Suborno"
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "SubornoIME" /f
```

## Restart-required warning

The message **“The installation/removal of a previous program was not completed”** means an earlier Setup or Uninstall queued a file operation for the next reboot. Restart Windows once to complete that already-pending operation, then run Setup again.

The installer no longer uses deferred replacement for the EXE or TSF DLL. If Windows cannot release a locked file, Setup stops and asks you to close Suborno and retry. The TSF DLL is marked for deletion at reboot only if Windows still has it locked during uninstall.

## Interrupted uninstall recovery

Run in an elevated Command Prompt:

```bat
"%ProgramFiles%\Suborno\Suborno.exe" --quit
regsvr32 /u "%ProgramFiles%\Suborno\SubornoTSF.dll"
```
