<p align="center">
  <img src="docs/assets/suborno-readme-hero.svg" alt="Suborno IME — Type Bangla. Anywhere. A native Windows Bangla input method." width="100%" />
</p>

<h1 align="center">Suborno IME</h1>

<p align="center">
  <strong>A modern, native Bangla typing experience for Windows.</strong><br/>
  Built with C++23, Win32 and the Windows Text Services Framework.
</p>

<p align="center">
  <a href="#architecture"><img alt="C++23" src="https://img.shields.io/badge/C%2B%2B-23-00599C?logo=cplusplus&logoColor=white" /></a>
  <a href="#windows-x64-release"><img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-0078D4?logo=windows&logoColor=white" /></a>
  <a href="#latest-ci-evidence"><img alt="Native TSF" src="https://img.shields.io/badge/Native-TSF%20%2B%20COM-16A085" /></a>
  <a href="LICENSE"><img alt="GPL 3.0 or later" src="https://img.shields.io/badge/License-GPL--3.0--or--later-6C63FF.svg" /></a>
  <a href="#production-readiness-decision"><img alt="Release status" src="https://img.shields.io/badge/Release-ON%20HOLD-EA5455" /></a>
</p>

<p align="center">
  <a href="#features">✨ Features</a> ·
  <a href="#architecture">🧩 Architecture</a> ·
  <a href="#build--test">🛠️ Build</a> ·
  <a href="#project-status--production-readiness">🚦 Project Status</a> ·
  <a href="#documentation">📚 Documentation</a>
</p>

Suborno is a native Windows Bangla input method built with C++23, the Windows Text Services Framework (TSF), and a Win32 desktop host. It provides five layouts: Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.

Suborno registers exactly one TSF profile, `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`, under the built-in **English (United States)** identity (LANGID `0x0409`). All five layouts run on that one profile; the active layout is not a TSF profile choice: it is the `CurrentLayout` DWORD under `HKCU\Software\Suborno`, selected from the Top Bar or tray menu. The legacy per-layout profile GUIDs (`...E502`-`...E505`) are not registered any more; upgrade and uninstall remove them if an older version left them behind. Suborno does not install a Bengali Windows language pack or use a global keyboard hook. Choose a layout from the Suborno Top Bar or tray menu; use `Ctrl + Alt + B` to toggle Bangla typing and English passthrough. The Windows language bar indicator is Hidden by default (applied only with user consent), and with Windows per-app input enabled Suborno activates its profile in the foreground app so Bangla follows you between apps.

## ✨ Features

<table>
  <tr>
    <td width="50%">
      <h3>⌨️ Five Bangla layouts</h3>
      <p>Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo) and Probhat.</p>
    </td>
    <td width="50%">
      <h3>🪟 Native Windows integration</h3>
      <p>Built around Win32 and Windows TSF/COM—not a browser wrapper.</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>🌐 Works across desktop apps</h3>
      <p>Designed for Notepad, browsers, editors, terminals and other TSF-aware applications.</p>
    </td>
    <td>
      <h3>🔒 Existing English language identity</h3>
      <p>Uses the existing English (United States) profile identity; no Bengali language pack or global keyboard hook.</p>
    </td>
  </tr>
</table>

### 🧭 Quick Navigation

| Explore | Explore |
|---|---|
| [🧩 Architecture](#architecture) | [🛠️ Build & Test](#build--test) |
| [📌 Project Status](#project-status--production-readiness) | [🗺️ Remaining Roadmap](#remaining-roadmap) |
| [🚀 Launch Checklist](#production-launch-checklist) | [📚 Documentation](#documentation) |

## 🧩 Architecture

The root CMake project is the canonical build:

- 🧠 `src/core/` — portable C++23 typing engine, phonetic transliteration, fixed layouts, composition, Unicode and Bengali processing.
- 🧭 `src/application/` — application commands, configuration and input/layout services.
- 🧰 `src/infrastructure/` — configuration storage, dictionary loading, logging and diagnostics.
- 🖼️ `src/presentation/windows/` — shared native Windows presentation primitives.
- 🔌 `src/platform/windows/` — Windows integration, registry/COM support and TSF implementation.
- 🪟 `apps/desktop/` — `Suborno.exe` Win32 desktop host, Top Bar, tray menu, settings, on-screen keyboard, layout editor and related UI.
- 🩺 `apps/diagnostics/` — native diagnostics executable.
- 🎨 `resources/` — dictionaries, layout data, fonts, icons, images and other runtime assets.
- 🧪 `tests/` — unit, integration, layout, architecture, Windows TSF and test-only upstream differential tests. The pinned upstream reference parsers remain test-only and are not linked into the production executable.
- 📦 `installer/windows/` — Inno Setup x64 installer definition.
- ⚙️ `cmake/` and `.github/workflows/` — compiler policy, build configuration, analysis, security and Windows/Linux verification.

## 🛠️ Build & Test

### 🐧 Portable Engine (Linux, GCC or Clang)

Requirements: CMake 3.25+, a C++23-capable GCC or Clang toolchain, and Ninja.

```sh
cmake --preset linux-tests-release
cmake --build --preset linux-tests-release --parallel
ctest --preset linux-tests-release --output-on-failure
```

Run the additional strict GCC C++23 verification in a separate clean build directory:

```sh
bash scripts/run_tests.sh
```

Run AddressSanitizer and UndefinedBehaviorSanitizer checks:

```sh
cmake -S . -B build/linux-sanitized -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DSUBORNO_ENABLE_SANITIZERS=ON
cmake --build build/linux-sanitized --parallel
ctest --test-dir build/linux-sanitized --output-on-failure
```

### 🪟 Windows x64 Release

Requirements: Windows 10/11 x64, Visual Studio Build Tools with MSVC C++23 and Windows SDK, CMake 3.25+, Ninja, and Inno Setup 6.

```bat
scripts\build_windows.bat
scripts\build_installer.bat
```

The build creates the x64 `Suborno.exe` and TSF server DLL, runs CTest, stages binaries and runtime assets under `dist\staging-x64`, and creates `dist\installer\Suborno-Setup-x64.exe`. The installer registers the versioned TSF server (currently `SubornoTSF-1.0.8.dll`) and requires the current Windows user to have English (United States) with the standard US keyboard configured. The MSVC runtime is statically linked.

## 📚 Documentation

- 🏗️ [Architecture](docs/ARCHITECTURE.md)
- 🛠️ [Build instructions](docs/BUILDING.md)
- ⌨️ [Keyboard layouts and shortcuts](docs/KEYBOARD_LAYOUTS.md)
- 📥 [Installation](docs/INSTALLATION.md) and [uninstallation](docs/UNINSTALLATION.md)
- 🧪 [Testing and verification](docs/TESTING.md)
- 🩹 [Troubleshooting](docs/TROUBLESHOOTING.md)
- 📜 [License and attribution](docs/LICENSE_COMPLIANCE.md)
- 🚀 [Release process](docs/RELEASE_PROCESS.md)

## 📜 Licensing

Suborno is distributed under GPL-3.0-or-later. See [LICENSE](LICENSE) and the [third-party notices](LICENSES/THIRD_PARTY_NOTICES.md).


---

## 🚦 Project Status & Production Readiness

> **Status snapshot: 21 December 2026.** This section records the latest GitHub evidence inspected for the main branch and the open pull requests. It is not a claim that every source file or supported Windows configuration has been independently reviewed.

> **Status key:** 🟢 PASS · 🟡 PARTIAL / IN PROGRESS · 🔴 FAIL · ⛔ BLOCKED · ⚪ NOT RUN · ⏭️ SKIPPED
>
> A passing check applies only to the commit and workflow run linked below; it is not an automatic guarantee for later commits.

### 📌 At a Glance

| Item | Evidence-backed status |
|---|---|
| Default branch | `main` |
| Main commit at snapshot | `8c70ae9` |
| Product build target | C++23, native Windows x64, TSF/COM, Win32 |
| Documented installer version | 1.0.8 |
| Latest UI audit work | [PR #18](https://github.com/jubayerhossaindev/banglaime/pull/18), Draft |
| PR #18 tested head | `061cc93` (live UIA element source; later commits may exist) |
| PR #19 | [Dead-code removal and installer-policy documentation](https://github.com/jubayerhossaindev/banglaime/pull/19), Draft, CI fully green at last inspection (18/18) |
| Published GitHub Release | None found at this snapshot |
| Overall completion percentage | **Not calculated** — there is no approved, weighted, evidence-backed requirements baseline. Reporting a guessed percentage would be misleading. |
| Release decision | **HOLD — not Production Ready** |

### 🧪 Latest CI Evidence

The successful main-branch baseline and the later PR verification must be kept separate. A pass on an earlier commit does not validate changes introduced afterward.

| Workflow / verification | PR #19 (last inspection) | PR #18 head `061cc93` |
|---|---:|---:|
| Linux C++23 build and CTest | ✅ PASS | ✅ PASS |
| Windows MSVC x64 build | ✅ PASS | ✅ PASS |
| Windows Clang x64 build | ✅ PASS | ✅ PASS |
| Formatting | ✅ PASS | ✅ PASS |
| Static analysis | ✅ PASS | ✅ PASS |
| Security workflow | ✅ PASS | ✅ PASS |
| CodeQL | ✅ PASS | ✅ PASS |
| WordPad real-keyboard typing E2E | ✅ PASS | ✅ PASS |
| Full Windows installer / desktop typing E2E | ✅ PASS | ❌ **FAIL** — desktop typing step (see below) |

- [PR #18 latest inspected full CI run](https://github.com/jubayerhossaindev/banglaime/actions/runs/50846175309)

The PR #18 desktop-typing failure is deterministic across repeated runs. A diagnostic annotation identified the exact cause: in the Notepad Avro full-sentence test the words are produced correctly but **every space between words is missing** (`আমারসোনারবাংলাআমিতোমায়ভালবাসি` instead of `আমার সোনার বাংলা আমি তোমায় ভালবাসি`). This is treated as a product bug in TSF space-key handling during composition, not a test-expectation error; the assertion has not been weakened.

### ✅ Completed & Verified Areas

The main-branch baseline and the latest PR checks provide evidence for the following:

- Portable C++23 engine build and configured Linux CTest suite.
- Strict GCC C++23 build and test verification.
- Windows x64 MSVC and Clang builds and their configured test suites.
- Formatting, static analysis, Security workflow and CodeQL checks.
- Native TSF/COM architecture checks and required COM DLL exports.
- Single Suborno TSF profile (`...E501`) under the existing English (United States) language identity (`0x0409`), five layouts selected via the registry, legacy per-layout GUIDs (`...E502`-`...E505`) cleaned up on upgrade/uninstall; no additional Bengali language pack is required. (New contract: exact-commit CI evidence pending.)
- Static source guard against global keyboard hooks.
- Warning-free Inno Setup compilation in the successful main-branch run.
- Main-branch 1.0.8 fresh installation, five-layout typing verification, physical Top Bar selection, desktop typing in Notepad, Chrome, Edge, VS Code and Windows Terminal, dedicated WordPad typing, and uninstall/data-preservation checks.
- PR #18 adds an evidence-producing native UI audit entrypoint, a nine-surface coverage manifest, screenshots, UI Automation snapshots, traces and machine-readable reports. The audit implementation is explicitly partial; adding the runner is not proof that all UI requirements pass.

### 🚨 Critical Failures & Risks

| Issue | Observed result | Required follow-up |
|---|---|---|
| Desktop typing: spaces lost | Avro full sentence in Notepad loses every inter-word space; deterministic in CI | Fix TSF space-key handling so committing a composition also inserts the space; rerun exact-head E2E |
| Top Bar screenshot | Diagnosed as a test-harness issue (the Top Bar is intentionally small); capture now re-reads the live window rect and samples pixels | Exact-commit Windows runtime evidence |
| About / GPL viewer | Root cause fixed in code: the direct `--license` path opened the shorter notices document instead of the full GPL; audit now checks exact GPL text | Exact-commit Windows runtime evidence |

Additional verification gaps:

- **Accessibility — PARTIAL:** UIA providers now expose child controls with Invoke/Toggle/SelectionItem/ExpandCollapse/RangeValue patterns and a live element source with property-changed events. Exact-commit Windows runtime evidence, keyboard focus order for virtual controls, and human screen-reader verification remain outstanding. This is not an accessibility pass.
- **Visual review — NOT RUN:** Automated screenshots have not received human review against approved visual baselines.
- **DPI — NOT RUN:** 125%, 150% and 200% scaling matrix is outstanding.
- **Multi-monitor — NOT RUN:** Placement and monitor-edge behavior have not been verified across a multi-monitor topology.
- **Keyboard-only accessibility — NOT RUN:** Complete focus order and screen-reader behavior remain unverified.
- **Latest PR uninstall — SKIPPED:** The desktop-typing step fails, so subsequent uninstall/cleanup steps in that PR run are skipped. PR #19's green run does not replace a passing run for the PR #18 head.
- **Installer cleanup policy — decided (rename-then-delete):** Uninstall removes everything and frees the original DLL name immediately by renaming a still-mapped, already-unregistered TSF DLL to a unique `*.dll.delete-<random>` name, deleting it at once or queueing only that unique name for restart deletion; reinstalling without a restart is safe. Setup also fails closed if an older version left a restart-delete entry for the original DLL name. Windows E2E proof of the new contract is still pending.

### 🗺️ Remaining Roadmap

Priority legend: 🔴 **P0** = release-blocking failure or prerequisite · 🟠 **P1** = mandatory production acceptance · 🔵 **P2** = hardening or release administration.

Time ranges are planning estimates—not measured durations or delivery promises. Dependencies and the available test environment can change them.

| ID | Priority | Work item | Current status | Dependency / acceptance evidence | Planning estimate |
|---|---|---|---|---|---|
| R01 | 🔴 P0 | Fix or correctly diagnose the Top Bar screenshot assertion | 🟡 Diagnosed (harness), fix in code, runtime evidence pending | Inspect raw screenshot, geometry and capture metadata; rerun exact-head assertion | 0.5–1.5 days |
| R02 | 🔴 P0 | Fix About / GPL viewer content assertion | 🟡 Fixed in code, runtime evidence pending | Verify actual viewer content and readback against repository license source | 0.5–1 day |
| R03 | 🟠 P1 | Complete all nine native UI surfaces and their required interactions | 🟡 PARTIAL | Top Bar, Settings, OSK, Layout Editor, SyncType, About/License, themed menu, theme rendering and lifecycle evidence | 2–4 days |
| R04 | 🟠 P1 | Verify Settings save, cancel, reopen and restart persistence | ⚪ NOT RUN / 🟡 PARTIAL | Isolated user profile and persisted-value readback | 1–2 days |
| R05 | 🟠 P1 | Verify every OSK key's actual output and modifier combinations | ⚪ NOT RUN / 🟡 PARTIAL | Real text receiver and Unicode readback for every key and modifier path | 1–2 days |
| R06 | 🟠 P1 | Verify Layout Editor valid CRUD, duplicate/invalid rules and persistence | ⚪ NOT RUN / 🟡 PARTIAL | Add/update/delete, validation and close/reopen readback | 1–2 days |
| R07 | 🟠 P1 | Complete UI Automation and accessibility coverage | 🟡 Patterns + live state implemented; focus order and screen-reader verification outstanding | Accessible names, roles, states, bounds, focus, tab order, keyboard-only and screen-reader verification | 2–4 days |
| R08 | 🟠 P1 | Complete Top Bar, tray, submenu and theme-propagation paths | 🟡 PARTIAL | Every menu action, submenu, outside-click, keyboard navigation and all ten themes | 1–2 days |
| R09 | 🟠 P1 | Verify SyncType offline, network-error and clipboard-failure paths | ⚪ NOT RUN | Deterministic offline/error cases and user-visible feedback readback | 1–2 days |
| R10 | 🟠 P1 | Complete DPI and multi-monitor acceptance on supported Windows | ⚪ NOT RUN | 125%, 150%, 200%, monitor placement, clipping and Windows 10/11 evidence | 2–4 days |
| R11 | 🔴 P0 | Re-run installer lifecycle on the latest candidate | ⏭️ SKIPPED on PR #18 run | Fresh install, upgrade/reinstall, locked-DLL handling, retry, uninstall, COM/TSF cleanup and user-data preservation | 1–3 days |
| R12 | 🔴 P0 | Reconcile installer cleanup implementation, comments and documentation | 🟡 Rename-then-delete implemented; Windows E2E proof pending | Prove uninstall frees the DLL name and reinstall without restart works in Windows E2E | 0.5–1 day |
| R13 | 🔵 P2 | Final dependency, license, SBOM, checksum, provenance and signing review | ⚪ NOT VERIFIED as a complete release package | Inspect exact candidate artifacts; validate SPDX output and SHA-256; record actual Authenticode status | 1–2 days |
| R14 | 🔴 P0 | Final exact-commit release-candidate verification and publication | BLOCKED | All mandatory gates pass, evidence reviewed, release notes and verified artifacts published | 0.5–1 day after gates |

The estimates are engineering effort ranges only. The initial combined planning envelope is roughly **10–18 person-days**, excluding external delays such as access to suitable Windows 10/11 devices, multiple monitors, accessibility tools or a trusted signing certificate. Do not use these estimates as evidence of completion.

### 🎨 Native UI/UX Audit Coverage Still Required

The machine-readable contract is [`tests/e2e/ui_surface_manifest.json`](tests/e2e/ui_surface_manifest.json). Its nine surfaces are marked `PARTIAL_AUTOMATION`; the manifest describes required scope, not passing results.

Remaining contract scope includes:

- 🧭 **Top Bar and menus:** Every action, submenu entry, keyboard path, outside-click dismissal, focus/hit target and theme propagation.
- ⚙️ **Settings:** Every control, validation state, Save/Cancel/close path and persisted readback after restart.
- ⌨️ **On-Screen Keyboard:** Actual output for every visible key, modifier combinations, mode switching and lifecycle.
- 🧩 **Layout Editor:** Valid rule CRUD, duplicate and malformed-rule rejection, preview correctness and persisted state.
- 🔄 **SyncType:** Offline/network failures, clipboard failure, accessible feedback and data-leakage checks.
- 📜 **About and License:** Complete GPL and third-party notice content, scrolling, links, version correctness and honest offline-update status.
- 🎨 **Themed menus and theme rendering:** Keyboard navigation, submenu placement, all ten themes, contrast, font fallback, clipping and baseline comparison.
- 🔁 **Application lifecycle:** Single-instance behavior, tray lifecycle, launch/relaunch, restart and clean shutdown.
- ♿ **Cross-cutting acceptance:** UI Automation property assertions, screen-reader/keyboard-only review, human visual review, DPI matrix and multi-monitor testing.

See the [Native UI/UX Audit Plan](tests/e2e/UI_UX_AUDIT_PLAN.md) for the execution contract and evidence rules.

### 🚀 Suggested Delivery Sequence

1. 🧯 **Stabilize:** Fix the TSF space-key bug behind the deterministic desktop-typing failure, and obtain exact-head runtime evidence for R01 and R02, without weakening valid assertions to hide real defects.
2. 🎨 **Complete UI verification:** Expand interaction, readback, persistence and accessibility coverage across all nine surfaces.
3. 🪟 **Complete Windows acceptance:** Run the DPI/multi-monitor and keyboard/accessibility matrix on suitable Windows environments.
4. 📦 **Revalidate installer:** Resolve the cleanup-policy discrepancy and rerun fresh install, upgrade/reinstall, locked-DLL handling, uninstall and data-preservation tests.
5. 🔐 **Prepare release candidate:** Review dependencies, license notices, SBOM, checksums, artifact provenance and signing status.
6. 🚀 **Approve and publish:** Run every mandatory CI workflow on the exact release commit, review all evidence, then publish the x64 installer with release notes, checksum and SBOM.

### ✅ Production Launch Checklist

A checked item must have reproducible evidence attached to the release record. A source file, workflow definition or screenshot alone is not proof of a completed acceptance test.

#### 🧪 Build, Quality & Security

- [ ] Linux C++23 build and full configured CTest suite pass on the release commit.
- [ ] Windows x64 MSVC build and CTest pass on the release commit.
- [ ] Windows x64 Clang build and CTest pass on the release commit.
- [ ] Formatting and static analysis pass on the release commit.
- [ ] Security and CodeQL workflows pass on the release commit.
- [ ] Required dependency, license and source-provenance review is complete.

#### ⌨️ TSF, Typing & Product Behavior

- [ ] The single Suborno TSF profile (`...E501`) registers and activates under the documented existing English (US) `0x0409` identity, legacy GUIDs `...E502`-`...E505` are absent after upgrade/uninstall, all five layouts type via the registry-selected layout, the language bar indicator is Hidden by default (consent-gated), and per-app foreground activation works.
- [ ] Real Bengali Unicode typing passes for all five layouts in the documented desktop application matrix.
- [ ] Physical Top Bar selection, tray selection, layout persistence and English passthrough are verified.
- [ ] No unexpected Bengali language pack, global keyboard hook or prohibited runtime dependency is introduced.

#### 🎨 UI, Accessibility & Compatibility

- [ ] All nine native UI surfaces have complete, evidence-backed acceptance results.
- [ ] Every required control and menu interaction has a meaningful state/readback assertion.
- [ ] Settings persistence and Layout Editor CRUD are verified after reopening/restarting.
- [ ] Every OSK key and modifier path has actual output verification.
- [ ] UI Automation names, roles, states, focus order and keyboard-only operation are accepted.
- [ ] Screen-reader and human visual review are recorded.
- [ ] Windows 10/11, 125%/150%/200% DPI and supported multi-monitor behavior are verified.

#### 📦 Installer & Release

- [ ] Fresh install, upgrade, reinstall and uninstall all pass on the release candidate.
- [ ] Locked TSF DLL behavior, retry, COM/profile cleanup and selected DLL deletion policy are verified.
- [ ] Per-user preferences, custom dictionaries and unrelated startup entries are preserved as specified.
- [ ] Installer compiles without warnings and contains only reviewed release files.
- [ ] GPL and third-party notices are complete in the packaged installer.
- [ ] SHA-256 checksum is generated from and verified against the exact published installer.
- [ ] SPDX SBOM is validated against the exact staged/released files.
- [ ] Authenticode signing is verified if a trusted signing certificate is available; otherwise the unsigned status is explicit.
- [ ] All mandatory exact-commit release gates pass and all evidence is reviewed.
- [ ] GitHub Release is published with installer, checksum, SBOM, release notes and source commit reference.

### 🔀 Open Pull Requests to Reconcile

Do not merge an open PR solely because it is marked open or mergeable. Compare its diff with `main`, preserve verified behavior and rerun the relevant exact-head tests first.

| PR | Scope | Required action |
|---|---|---|
| [#18](https://github.com/jubayerhossaindev/banglaime/pull/18) | Native UI audit | Keep Draft until failures are fixed, artifacts reviewed and mandatory outstanding scope is completed or explicitly accepted. |
| [#9](https://github.com/jubayerhossaindev/banglaime/pull/9) and [#2](https://github.com/jubayerhossaindev/banglaime/pull/2) | TSF lifecycle, installer and hardening | Reconcile changes with the merged main implementation; do not overwrite newer fixes. |
| [#7](https://github.com/jubayerhossaindev/banglaime/pull/7) | TSF activation | Compare against main's current activation behavior and regression tests. |
| [#8](https://github.com/jubayerhossaindev/banglaime/pull/8) | Bornomala UI font preference | Verify product requirements, font licensing and actual UI behavior. |
| [#16](https://github.com/jubayerhossaindev/banglaime/pull/16) | National/Probhat upstream differential tests | Check overlap with merged test coverage and retain useful independent regression cases. |
| [#10](https://github.com/jubayerhossaindev/banglaime/pull/10) | BornoTSF `0x0845` profile model | Do not merge blindly: it conflicts with the current main architecture using existing English (US) `0x0409`. A language-model change requires an explicit product/architecture decision and full migration verification. |

### 🛑 Production Readiness Decision

> <img src="https://img.shields.io/badge/RELEASE-HOLD-EA5455?style=for-the-badge" alt="Release hold" />
>
> **Suborno IME is not yet Production Ready.**

The core engine, build matrix, WordPad TSF typing and PR #19 installer baseline have substantial passing evidence. PR #18 still fails the desktop-typing E2E deterministically (spaces lost between words), and accessibility runtime evidence, keyboard focus order, visual review, DPI/multi-monitor acceptance, the installer cleanup-policy decision and latest-head uninstall evidence remain incomplete.

The release decision changes only after the required work above has been implemented, run on the exact candidate commit and reviewed with reproducible evidence.

### 🔗 Evidence References

- [Repository](https://github.com/jubayerhossaindev/banglaime)
- [PR #18 native UI audit](https://github.com/jubayerhossaindev/banglaime/pull/18)
- [PR #19 dead-code removal and installer-policy documentation](https://github.com/jubayerhossaindev/banglaime/pull/19)
- [PR #18 latest inspected full CI run #50846175309](https://github.com/jubayerhossaindev/banglaime/actions/runs/50846175309)
- [Release process](docs/RELEASE_PROCESS.md)
- [Testing plan](docs/TEST_PLAN.md)
- [Testing and verification](docs/TESTING.md)
- [UI audit plan](tests/e2e/UI_UX_AUDIT_PLAN.md)
- [UI surface manifest](tests/e2e/ui_surface_manifest.json)
