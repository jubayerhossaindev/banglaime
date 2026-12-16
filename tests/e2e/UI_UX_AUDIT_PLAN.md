# BanglaIME — Complete Native UI/UX Audit Contract

## Objective

Audit the existing UI only. Do not redesign, add features, change product behavior, or refactor unrelated code as part of an audit. Fix a confirmed defect only when the task explicitly enters remediation; preserve existing visual and behavioral intent.

The coverage contract is `ui_surface_manifest.json`. It enumerates every native desktop UI surface currently discovered under `apps/desktop`: Top Bar, Settings, OSK, Layout Editor, SyncType, About/License viewers, ThemedMenu, shared theme/rendering primitives, and application lifecycle.

## Mandatory audit layers

1. **Source-level UI inventory:** enumerate every source file, window class, hit zone, menu command, control, drawing routine, message handler, and state transition. Map every item to at least one assertion. Report unmapped code as a gap.
2. **Build/static checks:** compile the exact commit; run formatting, static analysis, resource checks, and existing unit/integration suites. A successful build is not a UI pass.
3. **Runtime visual audit:** capture real window screenshots for every screen and state. Review spacing, alignment, typography, clipping, contrast, focus/hover/pressed/disabled states, scaling and monitor-edge placement against approved baselines and platform guidance. No screenshot means no visual PASS.
4. **Interaction audit:** operate every visible control through mouse and keyboard; test positive, negative, boundary, cancellation, dismissal, repeated-use and error paths. Assert resulting application state, not just that a click occurred.
5. **Accessibility audit:** collect UI Automation control view and raw view where possible; assert Name, AutomationId, ControlType, IsEnabled, IsOffscreen, BoundingRectangle, keyboard focusability, tab order, accessible labels and keyboard-only completion. Native owner-drawn surfaces must have explicit accessibility strategy; UIA tree absence is a finding, not a pass.
6. **Persistence/lifecycle audit:** save, cancel, close, reopen, restart, switch active layout and verify state readback. Check duplicate process, orphan windows, tray lifecycle and clean shutdown.
7. **Regression audit:** compare screenshot baselines only at matching OS, DPI, theme, font and window geometry. Use explicit tolerances and review diffs; never auto-update baselines to hide regressions.
8. **Evidence/report audit:** store environment metadata, exact commit, screenshots, UIA trees, action traces, stdout/stderr, test results, baseline diffs and coverage matrix as workflow artifacts.

## Coverage rules

- Every surface and every item in `ui_surface_manifest.json` must be represented in the test inventory.
- Every control is tested at default, hover, pressed, disabled (when applicable), keyboard-focus and error/boundary states.
- Every menu entry and submenu is activated, dismissed, and keyboard-tested.
- Every setting is changed, saved, reopened and read back; Cancel must discard draft changes.
- All ten themes and all supported layout options are covered. Do not infer ten-theme coverage from testing one theme.
- OSK coverage includes every key and modifier, with output verified in a real receiving application.
- Test at 100%, 125%, 150% and 200% DPI where the runner supports those display modes; otherwise report each unavailable scale as BLOCKED.
- Test single-monitor and multi-monitor placement; do not claim multi-monitor coverage from a single display.
- Real TSF typing is separately verified in each available target application. A profile activation log alone does not prove text insertion.
- Installer, upgrade and uninstall tests are tracked separately from UI visual/interaction coverage.

## Status semantics

- **PASS:** assertion executed on the exact commit and has reproducible evidence.
- **FAIL:** assertion executed and observed behavior violated its acceptance criteria.
- **BLOCKED:** required capability/environment/application is unavailable.
- **NOT RUN:** not executed.
- **IN PROGRESS:** actively executing and not yet complete.

Never mark a parent surface PASS while any mandatory child assertion is FAIL, BLOCKED or NOT RUN. Publish counts at assertion level and surface level. Report coverage denominator and exclusions. Do not claim “100% audited” unless every manifest item has a completed evidence-backed result.

## Known harness constraints to resolve before runtime claims

- GitHub-hosted Windows runners commonly execute in a non-interactive service session; screenshot and physical-input/UIA tests must explicitly detect this and report BLOCKED rather than fabricate success.
- Use an interactive, disposable Windows VM/runner for full desktop tests. Do not mutate the developer's everyday profile or install/uninstall TSF on an uncontrolled machine.
- UI Automation data collection is not itself an accessibility pass: add control-specific expectations and keyboard navigation assertions.
- Screenshot capture is not a visual audit until the image is reviewed against acceptance criteria or a deterministic baseline.
- Keep test process ownership explicit. Never close a pre-existing user Suborno process.

## Required deliverables

- `ui_surface_manifest.json`: executable list of surfaces, states, interactions and assertions.
- `coverage_inventory.csv/json`: all tracked files mapped to verification level, with explicit per-file status.
- `screenshots/`: real screenshot evidence grouped by surface/state/theme/DPI.
- `uia/`: UIA snapshots and control assertion results.
- `traces/`: action timeline and state readbacks.
- `logs/`: build, test, app, installer and failure logs.
- `report.json`, `report.md`, `junit.xml`, `index.html`: assertion-level evidence-linked results.

## Current honest status

The initial native runner is scaffolding, not a complete audit. It currently attempts Settings and OSK launch/capture and delegates real typing to the existing desktop typing script. The manifest deliberately lists additional required coverage. Until those tests are implemented and executed on an interactive Windows desktop, the complete UI/UX audit remains **IN PROGRESS / NOT VERIFIED**.
