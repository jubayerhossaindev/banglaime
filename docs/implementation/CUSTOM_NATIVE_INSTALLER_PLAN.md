# Full custom native installer plan

Status: implementation branch `feature/custom-native-no-inno`. This is a
plan and behavior checklist, not proof. Local, CI, screenshot, and PC proof
are separate gates.

## Decision

- Inno is permanently removed: no stock UI, no silent engine, no `.iss`,
  no ISCC, no `unins000.exe`, and no sibling engine executable.
- No NSIS, WiX, MSIX, Electron, Qt, WebView, .NET, or Rust runtime.
- Keep the application, TSF DLL, engine, dictionary, settings, cleanup
  helper, and the custom Win32/Direct2D/DirectWrite installer UI code.
- One `Suborno-Setup-x64.exe` contains the payload. The installed
  uninstaller is the same native setup program copied as
  `SubornoUninstall.exe`; it is not a third-party engine.
- Only Suborno C++23 code and Windows system APIs are used. The existing
  static MSVC runtime setting remains, so no VC redistributable is needed.

## Process and trust model

1. The setup program starts `asInvoker`. It owns the custom UI and all
   per-user work, so the invoking user's HKCU/AppData/session are correct
   even when UAC uses another administrator account.
2. Machine work runs in the same executable through an elevated worker
   mode. The worker accepts only constrained install/uninstall requests,
   validates the embedded payload before destructive work, and never
   executes a DLL or helper path read from the registry.
3. The elevated worker extracts the new cleanup helper and TSF DLL from
   the verified payload into a fresh transaction directory. It does not
   trust the previously installed helper for upgrade preparation.
4. Per-user provisioning runs after machine installation in the original
   process: `--provision-input`, install-session activation arming, and
   the `.sbd` claim decision. A provisioning failure makes setup fail.
5. Per-user uninstall work runs in the original process: host quit,
   default-input restore, auto-start removal, indicator restore,
   per-user `.sbd` removal, and optional delete-all-data.
6. A custom install directory is a deployment option, not a GUI choice.
   User-writable, UNC/device, reparse-ancestor, or non-admin-writable ACL
   paths are refused in the shipped binary; there is no unsafe-path flag.
   CI installs under Program Files. A legacy recorded user-writable
   directory migrates to Program Files on install and remains
   uninstallable only when it exactly matches the recorded location.

## Payload

- Append-only payload archive at the end of the setup executable with a
  fixed footer. This avoids a second engine file and keeps the PE image
  itself unchanged.
- Manifest entries contain destination-relative path, byte size, flags,
  data offset, and SHA-256. The archive and footer have magic, version,
  bounds, total-size, and checksum validation.
- Duplicate paths, absolute paths, drive paths, `..`, empty components,
  truncated data, overlapping entries, unknown flags, and hash mismatches
  fail closed before installation changes anything.
- Payload destinations preserve the staged product exactly:
  `Suborno.exe`, `SubornoIME.dll`, `SubornoTsfCleanup.exe`, license/docs,
  `autocorrect.sbd`, `lexicon.pack`, `nextword.tsv`, provenance,
  `bn-khipro.mim`, Noto font/OFL, and every icon. Test-only staging
  helpers are not installed.

## Behavior checklist extracted before deleting the old script

- [ ] Stable AppId `{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}`; read the
      legacy `_is1` uninstall key for upgrade, remove it after success.
- [ ] Silent downgrade over a newer version is refused; GUI downgrade
      requires explicit confirmation.
- [ ] Clear only stale Suborno pending-restart entries; preserve every
      other program's entries.
- [ ] Fresh install defaults to Program Files; upgrade reuses the
      recorded directory; no folder page in the GUI.
- [ ] Ask only Suborno's tray host to quit, best effort. Never close or
      block on Explorer, browsers, editors, or other user applications.
- [ ] Unregister TSF with the new payload DLL during upgrade; verify the
      CLSID and single `0x0845` profile, and absence of legacy profiles.
- [ ] Rename old files aside without deleting them until the new install
      commits. Locked files keep unique `.delete-` names; only unique
      names may be queued for restart deletion. No restart is demanded.
- [ ] Roll back partial file/registry work. A failed upgrade must not
      leave a new host with an old DLL or a removed profile with a live
      default override.
- [ ] Font policy: identical existing font is kept without claiming
      ownership; a different non-owned font is left untouched; an owned
      font may be replaced/removed only when its hash still matches the
      payload font. Keep the OFL text.
- [ ] Create Start Menu shortcuts and the optional desktop shortcut.
- [ ] Register `Suborno.BinaryDictionary` and `OpenWithProgids`; never
      steal `UserChoice` or a foreign association.
- [ ] Register TSF, verify by registry readback, provision the original
      user, arm one install-session activation, and gate exit code 10 on
      registration/provisioning failure.
- [ ] Preserve settings and learned words on upgrade and default
      uninstall. Delete them only for the explicit delete-all choice.
- [ ] Uninstall restores English/default input in the live session,
      removes auto-start, restores the saved indicator state, removes
      only Suborno's association, shortcuts, files, DLL, profile, and
      uninstall entry, and permits reinstall without restart.
- [ ] Progress and logs come from completed work, never fake completion.
- [ ] Silent flags are documented and every CI caller uses the same
      parser. Legacy silent/install-dir/log/delete-all spellings are
      accepted by Suborno's own parser during migration.
- [ ] Six installer screens plus update-notification path, Light/Dark/
      Green, DPI, keyboard focus, desktop-icon checkbox, and delete-all
      checkbox. Same-to-same requires screenshot diff proof.

## Proof gates

1. Regression contract fails while any active Inno dependency remains.
2. Payload parser unit tests cover valid, corrupt, truncated, duplicate,
   traversal, overlap, and hash-mismatch archives.
3. Format, lint/static analysis, Linux build/CTest, clang-cl/xwin or
   msvc-wine Windows compile, and PowerShell analysis pass locally.
4. Only then push the branch. Main E2E must pass three times on one head
   before CI is called proven.
5. PC proof remains separate: install, exact sentence, one selection in
   already-open apps, Win+Space, Explorer, restart, upgrade with locked
   DLL, uninstall/reinstall, indicator, and screenshots.

## Explicit decisions and residuals

- No separate licence-acceptance screen: the reference flow has none;
  `LICENSE` is embedded, installed, and shown through About/help paths.
- No post-install launch/documentation checkboxes: Done offers the
  Bengali-start action only.
- Payload is uncompressed in v1 of the native format; setup size is a
  release metric, not hidden by a third-party compressor.
- Icons are top-level `assets/icons/*.ico` in the staging contract; a
  future nested icon must be added to the manifest deliberately.
- Missing payload source fails packing; it is never silently skipped.
- Unknown legacy silent switches fail with exit code 2 instead of being
  ignored. Documented compatibility spellings remain supported.
- Default setup log is a GUID-named temp file and its path is written in
  the log/progress output; failure UI copy must not claim success.
- Kill/power-loss journal recovery is not implemented and must not be
  claimed. Rollback covers handled failures before commit; provisioning
  failure after machine commit returns exit code 10 for repair reinstall.
- Payload SHA-256 proves integrity against corruption, not publisher
  authenticity. Authenticode signing remains a separate release gate;
  the archive parser tolerates a certificate suffix for that future step.

## Update 2026-12-26 (Figma truth + version 0.1.0)

- Installer window is 760x800 (Figma section), not 880x620. Design
  tokens (radius 14, border #e4eee5, green #067a3c/#0a7a3d, red
  #e0232e, ink #17211a/#33413a, Noto Sans/Serif Bengali) live in
  `apps/installer/main.cpp`; Figma has no variables.
- Flow: Welcome -> Features -> Installing -> Complete. Update
  notification / up-to-date and uninstall are separate flows.
  Duplicate Figma frames (Top Bar English, Settings General,
  Settings Topbar) resolve to one canonical design; no duplicate
  code or screens were created.
- Product version 0.1.0 (০.১.০, file version 0.1.0.0), single
  source `src/core/common/SubornoVersion.h`. Legacy installed
  1.0.8 migrates without downgrade block/fear; settings and
  learned words preserved (`apps/installer/VersionPolicy.h`,
  unit-tested). DLL filename is only `SubornoIME.dll`; the
  architecture contract rejects versioned DLL filenames and the
  old version on active surfaces.
- Visual baseline: `tests/visual/baseline/installer/` holds the
  760x800 window crops; `scripts/visual_compare.py` reports
  SSIM/pixel-diff. Same-to-same PASS needs SSIM >= 0.99 and
  pixel diff <= 1% on CI screenshots; not yet measured.
