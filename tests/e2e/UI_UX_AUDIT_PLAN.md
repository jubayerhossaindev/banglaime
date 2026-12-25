# BanglaIME — Native UI/UX Runtime Audit Contract

## Purpose and scope

Audit the existing native UI only. Do not redesign screens, add product features, change product behavior, or refactor unrelated code. A test-only command-line entry point may expose an existing window for isolated verification; it must not change the window's product behavior.

The machine-readable scope is ui_surface_manifest.json. It includes nine native surfaces: Top Bar, Settings, OSK, Layout Editor, SyncType, About/License, ThemedMenu, shared theme rendering, and application lifecycle. apps/desktop/app_resource.h is included in the source inventory.

## Current automated entrypoint

The Windows installer E2E workflow invokes:

- tests/e2e/scripts/run_e2e.ps1 — primary entrypoint; inventories tracked files, imports the actual five-layout desktop typing and physical Top Bar typing reports, and invokes the native UI driver.
- tests/e2e/scripts/audit_native_surfaces.ps1 — opens existing native windows in an isolated interactive Windows session, captures screenshots/UIA trees, drives implemented control hit zones, verifies selected state readbacks, and emits JSON/Markdown/JUnit evidence.

apps/desktop/main.cpp supports audit launch arguments for existing windows: --settings, --osk, --layout-editor, --synctype, --about, and --license. These launch existing windows only. The executable must be built from the exact commit under test.

## Implemented runtime assertions (partial coverage)

The current driver executes the following subsets:

| Surface | Implemented runtime checks |
|---|---|
| Top Bar | Window launch and screenshot; shield reversible click; layout/tools/close popup open, screenshot and Escape dismissal. The preceding physical Top Bar click-to-typing E2E report is independently ingested for five layouts and five desktop targets. |
| Settings | Four tabs and screenshots; reversible owner-drawn checkbox hit zones; all three theme choices (Light/Dark/Green, with rendered background-pixel assertions) in the unsaved draft with screenshots; Start As, Orientation and Shortcut popup dismissal; the only supported Global (All Windows) switching mode is presented and asserted as a fixed read-only value; Topbar slider endpoints; Cancel dismissal. |
| OSK | Initial screenshot; minus/plus, ENG/Bangla and close controls; source-derived hover sweep over every visible key; representative physical key sequence in test-owned Notepad with Bengali Unicode clipboard readback; Shift/Caps/Ctrl paired modifier clicks. |
| Layout Editor | Native edit controls located by control IDs and set/read back cross-process; keyboard tab stops; live input readback; five layout pills; empty/incomplete validation; valid custom rule add/update with JSON readback; activate Borno and verify saved and updated rules through live TSF typing without restarting client; Escape dismissal. |
| SyncType | Initial screenshot; Copy IP and IPv4 clipboard readback; Escape dismissal. |
| About/License | About screenshot; offline update control; GPL and third-party viewer content read through real read-only EDIT controls; Escape dismissal. |
| ThemedMenu | Top Bar layout/tools/close popup opening, capture and Escape dismissal; keyboard Down+Enter selection; temporary keyboard focus and restoration to the invoking text application with assertion that Enter did not leak into that app. |
| Theme rendering | Three Settings draft theme selections (Light/Dark/Green), screenshots and background-pixel assertions; current runner DPI metadata. |
| Application lifecycle | Separate process-owned launches and clean --quit shutdown for seven windows/scenarios. |

The current execution_status values in the manifest intentionally read PARTIAL_AUTOMATION. Listed states and interactions remain required scope; they are not assertions that all such cases have passed.

## Required audit layers

1. **Source inventory:** enumerate all tracked files and map native UI source to surfaces. A mapping is not a per-file test result. Report unclassified or unmapped code explicitly.
2. **Build/static verification:** build the exact tested commit; run formatting, static analysis, resource validation, and existing unit/integration suites. A successful build is not a UI pass.
3. **Runtime visuals:** capture real window images for each executed state. A screenshot is evidence of rendering only; visual design quality passes only after a human-reviewed or deterministic approved-baseline comparison.
4. **Interactions:** physically exercise the control and verify the resulting state. For owner-drawn controls, source-derived hit zones are allowed only when they are grounded in the implementation. A click without state readback is not a complete behavior assertion.
5. **Accessibility:** collect UIA control-view trees and assert Name, AutomationId, ControlType, enabled/offscreen state, bounds, focusability, tab order, and keyboard-only completion. Root-only UIA trees are gaps, not passes.
6. **Persistence/lifecycle:** exercise Save, Cancel, close, reopen, restart, profile/layout changes, tray lifecycle and clean shutdown. Ensure disposable state cannot damage the developer's profile.
7. **Regression:** compare baselines only when OS, build, DPI, theme, font and geometry match. Never auto-update baselines to hide differences.
8. **Evidence:** preserve commit SHA, environment, screenshots, UIA JSON, traces, stdout/stderr, test results, typing reports, source inventory and JUnit output.

## Explicitly outstanding

The current automated driver does not yet prove full 100% UI/UX coverage. Outstanding work includes:

- Every individual Top Bar action, every submenu entry, and all theme-propagation paths.
- Every OSK key's actual text output and all modifier combinations; current coverage is all-key hover plus a representative live output sequence.
- Layout Editor duplicate-rule update (BUG-023: re-adding an existing Roman key updates its value in place, last value wins, no duplicate JSON keys) and malformed-rule rejection, rule deletion (not implemented in the current UI), full application restart persistence, and explicit disk-write failure feedback scenarios.
- SyncType offline/network-failure behavior, clipboard-open failure and feedback accessibility.
- Submenu switching, outside-click dismissal, monitor-edge placement and full keyboard traversal of every submenu entry.
- Manual visual review and approved screenshot baselines for all supported states and three themes (Light/Dark/Green).
- 125%, 150%, 200% DPI and multi-monitor geometry.
- Control-by-control UIA property expectations, keyboard-only focus order, screen-reader behavior and accessible controls for custom-drawn surfaces.
- Full settings persistence readback after restart, and tests for every Save/Cancel/close path.
- Installer/upgrade/uninstall test report ingestion into a single aggregate report. Installer lifecycle is independently tested elsewhere in the workflow.

These must remain BLOCKED or NOT RUN until actually executed with reproducible evidence. The current native audit report explicitly records manual visual sign-off, additional DPI scales, multi-monitor testing and full keyboard-only focus as NOT RUN.

## Status semantics

- **PASS:** assertion ran on the exact commit and has reproducible evidence.
- **FAIL:** assertion ran and violated its acceptance criteria.
- **BLOCKED:** required capability/environment is unavailable.
- **NOT RUN:** not executed.
- **PARTIAL_AUTOMATION:** a surface has an implemented subset; remaining manifest entries are not implied to pass.

Never convert BLOCKED or NOT RUN to PASS. Never claim “100% audited” while any manifest item lacks an evidence-backed result. A green workflow means the checks that ran passed; it does not imply all UX criteria are complete.
