# Uninstalling Suborno IME

## Clean uninstall

1. Save your work. Close applications that may be using Suborno's TSF service (Word, Notepad, browsers, terminals, File Explorer, and other text applications).
2. Open **Windows Settings → Apps → Installed apps** or Start Menu → **Uninstall Suborno**.
3. Approve UAC using the same Windows account that installed Suborno.
4. Before deleting files, the uninstaller uses the Windows Restart Manager to identify processes that have `SubornoTSF.dll` loaded. It asks for permission in interactive mode, requests a graceful shutdown (never force-kills applications), unregisters the TSF profile and COM server, and restarts applications that registered for restart.
5. If an application refuses to close, or Windows cannot release the DLL, uninstall is cancelled before files are removed. Save your work, close the named applications manually, and retry.
6. After the TSF clients are released, the uninstaller removes application files and empty product directories, then removes the installing user's settings, startup entry, and `%APPDATA%\Suborno` learned data.

The installer stores an owner marker under the original interactive user's settings. Uninstall cleanup verifies that marker before deleting user data. If UAC is supplied credentials for a different administrator, cleanup must not touch that administrator's profile or another user's files. In that situation, sign in as the original user and use the manual commands below.

Windows Restart Manager can restart only applications that registered for restart. Any affected application that does not support automatic restart may need to be reopened manually after uninstall.

## Silent uninstall

Run from the same Windows account that installed Suborno:

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="%TEMP%\Suborno-Uninstall.log"
```

Silent uninstall requests a graceful close from applications using the TSF DLL. It does not force-terminate applications. If an application refuses to close, the uninstall aborts and the log records the failure; close the reported app manually and retry.

## Manual cleanup when a different administrator account was used

Open a non-elevated Command Prompt as the original user:

```bat
reg delete "HKCU\Software\Suborno" /f
rmdir /s /q "%APPDATA%\Suborno"
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "SubornoIME" /f
```

## Restart-required warning

The message **“The installation/removal of a previous program was not completed”** means an earlier Setup or Uninstall queued a file operation for the next reboot. Restart Windows once to complete that already-pending operation, then run Setup again.

The installer no longer uses deferred replacement for the EXE. The TSF DLL is removed only after Restart Manager has released its loaded instances. If Windows cannot release it, uninstall stops before deleting the rest of the installation instead of leaving a partially removed installation.

## Interrupted uninstall recovery

Run in an elevated Command Prompt:

```bat
"%ProgramFiles%\Suborno\Suborno.exe" --quit
regsvr32 /u "%ProgramFiles%\Suborno\SubornoTSF.dll"
```
