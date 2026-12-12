# Uninstalling Suborno IME

A successful full uninstall removes Suborno immediately. **A Windows restart is never used to finish deleting Suborno files.**

## Interactive uninstall

1. Open **Windows Settings → Apps → Installed apps**, or choose **Uninstall Suborno** from the Start menu.
2. Save your open documents. The uninstaller closes the Suborno tray process and asks Windows Restart Manager to release every loaded `SubornoTSF*.dll`.
3. If text applications still hold the TSF DLL after the normal close request, the cleanup helper shows the affected applications:
   - **Yes**: force-close the listed applications and continue. Save your work first; unsaved work may be lost.
   - **No**: cancel uninstall so you can close the applications yourself and retry.
4. After DLL users have exited, the uninstaller unregisters the Suborno COM server, all five TSF profiles and TSF categories, then immediately deletes every installed `SubornoTSF*.dll`.
5. It removes the Suborno startup value, `HKCU\Software\Suborno`, `%APPDATA%\Suborno`, Start menu/Desktop shortcuts created by setup, and the installed application directory.

If a process cannot release the DLL or a cleanup step fails, uninstall stops before continuing with file/data removal. Close the listed applications and run uninstall again. **No pending-delete-at-restart operation is created.**

## Silent uninstall

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

Silent uninstall does not send `WM_QUERYENDSESSION`, `WM_CLOSE`, or any other shutdown request to text applications, and it never force-closes a process. If any process still holds a Suborno TSF DLL, uninstall returns an error immediately and leaves COM/TSF registration, program files, user settings, and AppData untouched. Close the text applications yourself, then rerun the command.

`/NORESTART` is included as an additional guard; successful uninstall does not require it and never schedules Suborno files for reboot deletion.

## After uninstall

The following Suborno-owned locations should no longer exist:

- `C:\Program Files\Suborno` (or the custom installation directory)
- `%APPDATA%\Suborno`
- `HKCU\Software\Suborno`
- `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\SubornoIME`
- Suborno COM/TSF registration and language profiles
- Start menu and optional Desktop shortcuts created by setup

The Windows language list and the built-in English (US) keyboard are not modified by uninstall.
