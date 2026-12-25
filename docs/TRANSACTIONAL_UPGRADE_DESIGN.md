<!-- SPDX-FileCopyrightText: 2026 Suborno IME Authors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Transactional upgrade: current residual and full design

Status: **design + one minimal rollback slice implemented; the upgrade is
not yet transactional.** Nothing in this document is runtime proof. The
static contract is `tests/architecture/upgrade_rollback_contract.cmake`;
Windows CI and real-PC proof are listed at the end and are still owed.

## Invariants any solution must keep

- The installed TSF DLL name is exactly `SubornoIME.dll`. No versioned
  side-by-side DLL name (`SubornoIME-1.0.9.dll` and similar) may be
  introduced to dodge the in-use problem; that decision is final.
- Upgrade never closes, or blocks on, user applications. Since
  2026-12-25 (real-PC screenshot: "still being used... Setup cannot
  continue" scared the user even though the host was not running) the
  old DLL/host/cleanup binaries are renamed aside to unique
  `*.delete-<random>` names (`--rename-for-upgrade`), new files take
  the original names, and only the unique names may be queued in
  `PendingFileRenameOperations`. Only Suborno's own tray host is
  asked to quit, best-effort. `CloseApplications=no`, no automatic
  reboot.
- `regsvr32` is only ever passed a canonical path derived from `{app}`
  or the bootstrap DLL embedded in Setup, never a registry value.
- Per-user state (settings, learned words, captured previous input
  configuration) survives upgrade and default uninstall.
- A success claim requires registration readback plus per-user
  provisioning exit code, as today. A rollback claim requires the same
  readback for the restored previous version.

## Current sequence and its failure windows

`PrepareToInstall` runs external actions Inno Setup does not log:
extract bootstraps (preflight), ask only Suborno's own tray host to
quit (best-effort), unregister the TSF server with the embedded
bootstrap DLL, then rename the old DLL/host/cleanup binaries aside to
unique names. Only after
that does Inno copy files, write registry/icons, finalize the
uninstaller, and run `CurStepChanged(ssPostInstall)` registration and
per-user provisioning.

Inno Setup's own cancel/failure rollback replays inverse operations
from its uninstall log. Actions performed by Pascal Script or external
programs are not in that log, overwritten files are not restored to
their previous contents, and once the uninstaller is finalized the user
can no longer cancel and later errors do not roll back. Therefore:

| Window | State after failure/cancel today | Recovery |
| --- | --- | --- |
| Bootstrap extraction fails | Old install intact (preflight runs first) | Retry |
| Host quit not confirmed | Nothing closed; rename-aside still frees the original names | Continue; no user action |
| Unregister fails (possibly partly) | Old files present, registration state uncertain | **Now:** previous registration restored + readback-verified on the upgrade path (`RestorePreviousTsfRegistration`); if restore fails, message says so |
| Rename-aside fails after unregister | Old DLL present but unregistered; typing dead until re-run | **Now:** same restore as above |
| Cancel/fatal error during file copy, after old binaries renamed aside | Old version gone; Inno rollback removes newly logged files but cannot restore the externally renamed DLL, its registration, or overwritten file contents; mixed/partial install possible | Re-run Setup (repair over partial state) |
| Registration/provisioning fails in `ssPostInstall` | New files remain, partial registration rolled back, failure reported with non-zero exit; old version already renamed aside | Re-run Setup |
| Setup killed / power loss after `PrepareToInstall` | Same as cancel during copy, plus no code runs at all | Re-run Setup; no journal exists to detect the interrupted transaction |

The implemented slice closes only the unregister/rename-failure window.
It deliberately does not rename-and-restore the DLL across the copy
phase: restoring only the DLL while `Suborno.exe`, the cleanup helper,
dictionaries and registry entries are new or partial would create a
mixed-version install whose host/DLL compatibility is unproven, and
claiming "transactional" for that would be false.

## Why graceful close is disruptive, and the options

The DLL is mapped into every text application using Bangla input, so an
in-place same-name replacement cannot overwrite it while mapped. The
former policy closed those applications gracefully (save prompts
included) or failed closed with a scary message. Options considered,
in increasing risk order:

1. **Keep graceful close (former).** Proven shape, disruptive: an
   upgrade can close Notepad/Chrome/VS Code, and a later failure leaves
   them closed for nothing.
2. **Host-only close + fail closed listing blockers.** Only quit
   Suborno's own host; if other applications still map the DLL, stop
   before unregistering and name them. Less disruptive, more friction:
   the user must close text applications manually before upgrading.
   This is a product/UX decision, not a silent behavior change.
3. **Rename-while-mapped, no application close.** A mapped DLL can be
   renamed on the same volume (the uninstall path already relies on
   this). Rename the old DLL to a unique backup name, install and
   register the new `SubornoIME.dll`, and let already-running
   applications keep the old code until they restart. Risks needing
   proof before adoption: mixed old/new IME objects in one session,
   the old host process and Top Bar versus the new host singleton,
   settings-format compatibility between old DLL and new host, and
   TSF profile re-activation in processes that loaded the old DLL.
   **Adopted 2026-12-25** after the real-PC block screenshot: the
   owner decided the scary block itself was the bigger product risk.
   CI locked-DLL upgrade leg proves no-block + lock-holder survival;
   mixed-session behaviour on a real PC remains owed proof.

## Full transactional design (not yet implemented)

A real transaction needs a journal, because `DeinitializeSetup` cannot
run when Setup is killed or power is lost, and a backup of everything
Setup will overwrite, not only the DLL.

### Phase 0 — journal and backup, before anything destructive

After bootstrap preflight and application close, before unregistering:

- Create a fresh uniquely named backup directory inside `{app}`
  (for example `{app}\.upgrade-backup-<random>`; `CreateDir` must fail
  if it already exists, never reuse a pre-created directory). `{app}`
  is normally admin-only under Program Files; the `/DIR=` user-writable
  residual means journal contents must still be validated, never
  trusted blindly.
- Write a journal/manifest inside it listing, for every file Setup is
  about to overwrite or delete (host exe, `SubornoIME.dll`, legacy
  DLLs, cleanup helper, dictionaries, assets, docs, icons): canonical
  destination path, backup name, and whether it existed before.
  Rename the DLLs and host exe into the backup (same volume, atomic,
  preserves ACLs); copy the remaining files. Any backup failure aborts
  before unregister/delete, with the old install intact.
- Snapshot the registry state Setup will change: COM CLSID
  `InProcServer32`, TSF profile keys, `.sbd` ProgId keys, and the
  uninstall entry version. Per-user provisioning state keeps using the
  existing captured-previous-configuration mechanism.
- Mark the journal state `prepared`. Only then unregister and let Inno
  copy the new files. The old DLL is renamed, never deleted, in this
  phase; its backup name must not match the `SubornoIME*.dll` pattern
  the cleanup helper enumerates, and must never be queued for
  restart deletion under the original name.

### Commit point

The transaction commits only after `ssPostInstall` registration
readback **and** per-user provisioning both succeed. At commit
(`CurStepChanged(ssDone)` with the provisioning-success flag set):
delete the backup directory and journal. If backup cleanup fails
because a renamed file is still mapped, queue only that unique backup
name for restart deletion and log it; the installed name is never
queued.

### Rollback paths

- **Failure/cancel after Phase 0:** `DeinitializeSetup` runs even when
  Setup exits before installing, so it checks: journal present and
  commit flag not set means roll back — unregister the new DLL
  (canonical/bootstrap path only), remove new files listed in the
  manifest, rename/copy backups back, re-register the previous DLL,
  restore the registry snapshot, and verify by readback (CLSID path
  plus known profile). Delete the journal only after verified
  restore; if rollback itself fails, keep journal and backup, log
  loudly, and tell the user the next Setup run will recover first.
  The ordering of Inno's own uninstall-log rollback versus
  `DeinitializeSetup` must be proven with log markers in CI before
  this ships; the design must not assume it.
- **`ssPostInstall` provisioning failure:** commit flag stays unset, so
  the same rollback restores the previous version instead of leaving
  new files with dead typing. Per-user state partially changed by
  provisioning points at the same CLSID/profile/LANGID, so it remains
  valid for the restored DLL; indicator/default snapshots restore
  through the existing captured values.
- **Killed Setup / power loss:** no code runs, so the journal is the
  recovery record. The next Setup run checks for a journal before
  anything destructive (`InitializeSetup`/`PrepareToInstall`):
  validate every manifest path against an allowlist of canonical
  `{app}` destinations (reject absolute escapes, reparse points, and
  unknown filenames), then either complete the rollback to the old
  version and start a fresh transaction, or stop with a clear
  message. Silent setup recovers first, then proceeds; it never
  silently trusts or deletes an unvalidated journal.
- **Uninstall** is unchanged: it never restores registration, keeps
  the rename-then-delete policy, and additionally sweeps a leftover
  backup directory/journal if an interrupted upgrade left one.

### What this design still does not promise

- Applications closed gracefully in Phase 0 stay closed; rollback
  restores Suborno, not the user's application session. Removing that
  disruption needs option 2 or 3 above, separately proven.
- A backup inside `{app}` does not survive disk failure or a user
  deleting the install directory mid-transaction.
- Downgrade protection, signing, and the user-writable `/DIR=`
  residual are separate findings, not solved here.

## CI legs required before claiming transactional

In the existing Windows installer E2E job (ISCC compile is already
warning-free-gated there; ISCC is unavailable on the Linux dev host, so
script changes are BLOCKED locally and proven only in CI):

1. **Upgrade success:** install previous build, seed exact Bangla
   typing readback, upgrade, assert new typing, registration readback,
   and no backup directory/journal left behind.
2. **Prepare-failure restore (implemented slice):** make DLL deletion
   fail after unregister (or unregister fail partway) and assert the
   previous registration is restored by readback and typing still
   works; assert the failure message/exit code is honest. If fault
   injection proves impossible without a production test hook, say so
   in the job log instead of faking the leg.
3. **Kill during copy:** start upgrade, wait for the Phase 0 journal
   marker in the Setup log, kill Setup, assert journal+backup exist,
   re-run Setup, assert recovery restores the old version (typing
   readback) before completing the upgrade.
4. **Provisioning failure:** force `--provision-input` failure after
   files are copied; assert rollback to the previous version with
   typing readback, not merely a non-zero exit.
5. **Graceful-close contract:** a dummy process mapping the DLL that
   ignores shutdown must produce fail-closed with registration intact
   and no force-close, in both interactive and silent modes.
6. **No stale pending delete:** after every leg, assert
   `PendingFileRenameOperations` contains no entry for the installed
   `SubornoIME.dll` path.

## Real-PC proof still owed

- Upgrade over the currently installed build with Notepad/Chrome/VS
  Code open: observe exactly which applications close, save prompts,
  and whether typing works immediately after, without restart.
- Cancel/failure during an upgrade on the PC and confirm the previous
  version still types the exact test sentence, or record honestly
  that it does not until the full design lands.
- Restart after upgrade and after a recovered interrupted upgrade;
  uninstall/reinstall with no leftover backup/journal.
