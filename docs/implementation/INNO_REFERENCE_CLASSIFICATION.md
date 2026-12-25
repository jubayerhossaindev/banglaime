<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Legacy installer reference classification

Owner decision (2026-12-26): active installer dependency is zero.
The custom native setup contains its own UI, engine and embedded
payload. Remaining mentions of the previous installer are historical
records or migration cleanup targets, not build/runtime dependencies.

## Active dependency: none

- No `.iss`, wizard bitmap, ISCC step/cache/install, sibling engine,
  stock wizard, or generated third-party uninstaller is used.
- `custom_native_no_dependency_contract` scans active code, workflows,
  scripts, tests and tools and fails if an active dependency returns.
- The native engine recognizes the previous uninstaller filename only
  to remove/migrate an old installation.

## Historical records kept

- `CHANGELOG.md` — past release history.
- `docs/IMPLEMENTATION_PLAN.md` — dated implementation history.
- `docs/CLEANROOM_PORT.md` — provenance/port inventory history.
- `docs/audit/**` — dated audit snapshots.
- `docs/implementation/FINAL-IMPLEMENTATION-REPORT.md` and
  `docs/implementation/build-verification.md` — dated build reports.
- `docs/implementation/CUSTOM_NATIVE_INSTALLER_PLAN.md` — migration
  plan describing what was removed and why.

These files must not be used as current build instructions. Current
instructions are `README.md`, `docs/BUILDING.md`,
`docs/INSTALLATION.md`, `docs/UNINSTALLATION.md`, and
`docs/INSTALLER_CUSTOM_UI.md`.
