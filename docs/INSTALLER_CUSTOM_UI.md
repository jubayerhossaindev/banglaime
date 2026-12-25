<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Full custom native installer — UI and engine

Owner decision (2026-12-26): the installer is **full custom native
with no dependency**. A custom window driving a silent third-party
engine is not accepted.

## What ships

- One `Suborno-Setup-x64.exe`.
- Custom Win32 + Direct2D + DirectWrite UI in `apps/installer/main.cpp`:
  Welcome, Features, Installing, Update, Done, Uninstall, and the
  same-style update-notification screen.
- Suborno's own C++23 installer engine in
  `apps/installer/InstallerEngine.cpp`.
- Embedded payload archive in the same executable, with manifest,
  sizes and SHA-256 per file plus a whole-archive hash. Corrupt or
  truncated payloads fail closed.
- Static MSVC CRT; no VC redistributable and no third-party installer,
  UI, archive or runtime dependency. Windows system Win32, Direct2D,
  DirectWrite, COM, registry and shell APIs only.
- The setup starts `asInvoker` for the custom UI and original-user
  provisioning/cleanup. Machine work runs in the same executable's
  elevated worker mode after UAC.
- Installed uninstaller is the same native program copied as
  `SubornoUninstall.exe`.

## Safety contract

- Fresh install defaults to 64-bit Program Files. User-writable,
  UNC/device, reparse-ancestor and non-admin-writable ACL install paths
  are refused; the shipped binary has no unsafe-path override.
- Upgrade never closes user applications, blocks on a mapped DLL,
  shows a scary close-apps message, or demands restart.
- Old payload files are renamed aside to unique `.delete-*` names;
  new files are copied and hash-verified; TSF registration is read
  back before commit. Failure rolls back files, registry snapshots
  and the previous registration where possible.
- Settings and learned words survive upgrade and default uninstall.
  Delete-all is an unchecked checkbox / explicit silent flag.
- TSF profile is the single `0x0845` profile; stale `0x0409` and
  legacy per-layout profiles are removed.
- Original-user provisioning, `.sbd` claim/removal, autostart removal,
  indicator restore and delete-all run in the original-user parent,
  not in the elevated worker's account.
- Progress comes from real engine phases, never a fake timer.

## UI proof status

The seven screens render through `--screen=<name> --screenshot=<path>`
for visual regression. Light/Dark/Green palettes, Per-Monitor V2 DPI
scaling, keyboard Tab/Enter/Space, desktop-icon checkbox and
delete-all checkbox are implemented in the native window.

The visual probe renders seven screens in Light/Dark/Green from the
packed setup and asserts size/non-blank output. That is artifact proof,
not baseline SSIM proof. Screenshot baseline/diff, CI
install/upgrade/uninstall, exact typing, and real-PC proof are separate
gates. Same-to-same is **not** claimed until the approved baseline diff
and PC evidence pass.
