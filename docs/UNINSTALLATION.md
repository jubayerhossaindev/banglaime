# Uninstalling Suborno IME

## Interactive uninstall

1. Open **Windows Settings → Apps → Installed apps** or select **Uninstall Suborno** from the Start menu.
2. Confirm removal.
3. The uninstaller closes only Suborno's own tray host by running `Suborno.exe --quit`, unregisters the Suborno COM server and the single TSF profile (`...E501`) under Bangla (Bangladesh) `0x0845`, and also removes any legacy per-layout profile GUIDs (`...E502`-`...E505`) left by older versions, removes the matching startup entry, and removes the application files and shortcuts. It does not force-close Explorer, Windows Terminal, or other text applications.
4. Windows TSF hosts can keep an already-loaded DLL mapped after COM/profile unregistration; a mapped DLL cannot be deleted immediately, but it can be renamed. The uninstaller therefore renames it to a unique `SubornoIME.dll.delete-<random>` name and deletes it at once, or — if a process still maps it — queues only that unique renamed file (and the then-empty install folder) for deletion at the next Windows restart.
5. **No restart is needed before reinstalling.** The original DLL name is free as soon as uninstall finishes, everything else is removed immediately, and the queued entry can only ever delete the renamed leftover — never a newly installed DLL. Reinstall the same version right away if you like. (In-place upgrades are different: they fail closed while the old DLL is still mapped and never queue a delayed deletion. One exception: if an *older* Suborno version queued the original DLL name itself for restart deletion, the installer detects that entry and asks for one restart before installing, so the stale entry cannot delete the new DLL.)

## Silent uninstall

```bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="%TEMP%\suborno-uninstall.log"
```

Use the actual installation directory if you selected a custom path.

## Per-user data and startup settings

The elevated machine-wide uninstaller preserves `HKCU\Software\Suborno` preferences and `%APPDATA%\Suborno` dictionaries/custom files by default (owner decision 2026-12-23). Choosing "সব data মুছে ফেলো" at the uninstall prompt, or passing `/DELETEALLDATA=1` for a silent uninstall, deletes those settings and learned words as well. It removes the per-user `SubornoIME` Run value only when its command exactly matches the current installation's `Suborno.exe --tray` path. If the value points to a different installation or custom command, it is preserved. All unrelated Run values remain untouched.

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
regsvr32 /u "C:\Program Files\Suborno\SubornoIME.dll"
"C:\Program Files\Suborno\SubornoTsfCleanup.exe" "C:\Program Files\Suborno" --delete-dlls
```

The versioned TSF DLL name changes with the application release. Confirm the installed filename before running the manual `regsvr32` command.
