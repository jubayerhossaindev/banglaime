# Uninstalling Suborno IME

## Clean uninstall

1. Save your work and close the Suborno tray application. The current English-only build does not register a Windows input profile; Restart Manager remains as a safety check for DLLs loaded by older builds.
2. Open **Windows Settings → Apps → Installed apps** or Start Menu → **Uninstall Suborno**.
3. Approve UAC using the same Windows account that installed Suborno.
4. Before deleting files, the uninstaller uses Windows Restart Manager to identify any process that still has `SubornoTSF.dll` loaded (for example, an older installed build). In interactive mode it lists those applications and asks permission. Windows is asked to close them only with `RmShutdownOnlyRegistered`: **every affected application must have registered for restart**. The uninstaller never force-kills a process.
5. If even one affected application has not registered for restart, Restart Manager shuts down none of them and the uninstall is cancelled before files are removed. Save your work, close the named applications manually, and retry. This avoids terminating shells, terminals, or other applications that cannot be safely restarted.
6. After the TSF clients are released, the uninstaller removes application files and empty product directories, then removes the installing user's settings, startup entry, and `%APPDATA%\Suborno` learned data.

The installer stores an owner marker under the original interactive user's settings. Uninstall cleanup verifies that marker before deleting user data. If UAC is supplied credentials for a different administrator, cleanup must not touch that administrator's profile or another user's files. In that situation, sign in as the original user and use the manual commands below.

Windows Restart Manager can restart only applications that registered for restart. Any affected application that does not support automatic restart may need to be reopened manually after uninstall. The current Windows installer also removes every Suborno language profile and the old keyboard category during upgrade, so the Windows input switcher remains English-only (or retains only the other layouts already configured in Windows).

## Silent uninstall

Run from the same Windows account that installed Suborno:

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="%TEMP%\Suborno-Uninstall.log"
```

Silent uninstall only requests shutdown when every application using the TSF DLL has explicitly registered for restart. It never force-terminates processes. If any affected application is not restartable, no applications are shut down; uninstall aborts and records the failure. Close the reported apps manually and retry.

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
