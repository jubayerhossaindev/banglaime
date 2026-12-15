# Uninstalling Suborno IME

## What the uninstaller removes

The uninstaller uses Windows Restart Manager to identify processes that map the installed \`Suborno.exe\` or any \`SubornoTSF*.dll\` in the installation directory. It then removes the Suborno TSF profiles, categories and COM CLSID registration; verifies that the COM CLSID and TSF profile registry tree are gone; deletes every \`SubornoTSF*.dll\` immediately; and lets Inno Setup remove the remaining application files.

No TSF DLL is queued for deletion at reboot. A failed unregister or delete stops uninstall rather than leaving a silently broken registration.

## Interactive uninstall

The uninstaller first asks Windows Restart Manager to close applications normally so they can save open documents. If some applications still hold Suborno files, the uninstaller identifies them and asks before force-closing anything. Choosing **No** cancels the uninstall without unregistering COM/TSF or deleting files.

After an interactive uninstall, reopen any text editors or terminals that Restart Manager closed.

## Silent uninstall and deployment

Silent uninstall never sends shutdown messages, never force-closes a process, and never changes COM/TSF registration or files while a process is using a target binary. It returns **ERROR_BUSY (170)** and cancels the operation. Save your work, close text applications and the Suborno tray host yourself, then retry.

\`\`\`bat
"%ProgramFiles%\Suborno\unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
\`\`\`

The same fail-safe rule applies to silent upgrades.

## User data and shared assets

The uninstaller removes the current user's `SubornoIME` Run startup value only when its command exactly points to the installation being removed (`Suborno.exe --tray`). A Run value pointing to a different installation is preserved.

The elevated machine-wide installer deliberately preserves the current user's settings and custom dictionaries:

- \`HKCU\\Software\\Suborno\`
- \`%APPDATA%\\Suborno\`

This avoids deleting data belonging to a different account when UAC credentials are supplied for another administrator. Remove those user settings separately from the affected Windows account only when the user explicitly requests it.

The system-wide Noto Sans Bengali font is retained as a shared Windows font. It is not a TSF registration or an application-directory file.

## Repeated uninstall and reinstall

The uninstaller is idempotent for absent Suborno TSF profile/category/COM registrations. After a successful uninstall, the same installer can immediately install into the same directory again without a reboot. A second uninstall must also remove the second installation immediately.
