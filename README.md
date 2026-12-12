# Suborno IME

Native 64-bit Windows Bangla Input Method Editor (IME) written in **C++23**, **Windows Text Services Framework (TSF/COM)**, and **Win32 UI**, packaged with **Inno Setup** (`Suborno-Setup-x64.exe`).

> Derived from [BornoTSF](https://github.com/JayedAhsan/BornoTSF) and licensed under **GNU GPL v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE.md](LICENSE.md) and [docs/LICENSE_COMPLIANCE.md](docs/LICENSE_COMPLIANCE.md).

## Features

- **Native Windows TSF Architecture**: No Electron, browser runtime, global keyboard hook, or background web service. Registers five selectable Suborno input profiles under the existing **English (United States)** language (`0x0409`): Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat. Each input profile activates its matching C++23 layout. Suborno does not add a separate Bengali Windows language entry or install a Bengali language pack.
  - `SubornoTSF.dll` — In-process x64 COM/TSF Text Input Processor (`ITfTextInputProcessorEx`, `ITfKeyEventSink`, `ITfCompositionSink`, `ITfDisplayAttributeProvider`, Language Bar integration, Per-Monitor DPI-aware Candidate Window).
  - `Suborno.exe` — Native Win32 tray host and settings/keymap/about control panel (`--tray`, `--settings`, `--quit`).
- **Five Bangla Keyboard Layouts**:
  1. **Borno Phonetic** (`Ctrl+Alt+B` toggle, autocorrect via `assets/dictionaries/ac.json`, escape via `\`).
  2. **Avro Phonetic** (full syllable & conjunct transliteration, autocorrect via `ac.json`, zero external dependencies).
  3. **Khipro** (full compositional M17N engine powered by `assets/layouts/bn-khipro.mim`).
  4. **National (Jatiyo)** (both **Normal** Unicode order and **Traditional** pre-base kar order, including multi-consonant conjuncts).
  5. **Probhat** (both **Normal** and **Traditional** kar order).
- **Safe Editing & Composition**: Switching layouts or toggling Bangla/English (`Ctrl+Alt+B`), losing focus, or deactivating TSF safely commits active composition text without text corruption.
- **Bangla UI Font**: Candidate and On-Screen Keyboard surfaces prefer Bornomala when it is installed; the OS-default font option keeps Nirmala UI. Noto Sans Bengali remains bundled as a separate system font. External apps continue to use their own font settings.
- **Zero `System32` Pollution**: Application binaries and application assets remain inside `{app}` (`C:\Program Files\Suborno`); the shared font is installed in Windows Fonts and the TSF DLL is registered cleanly via 64-bit COM.

## Windows Language Prerequisite

Before installing, the current Windows user must have **English (United States)** (`en-US`, LANGID `0x0409`) in the Windows language list with the standard US keyboard input method (`0409:00000409`). The installer checks both conditions and blocks installation, including silent installation, when either is missing.

To configure it, open **Settings → Time & language → Language & region**, add **English (United States)**, and make sure the **US keyboard** is present. You do not need to change the Windows display language or add a Bengali language or language pack. Suborno registers its five TSF profiles under the existing English (US) language only.

## Project Structure

- `src/engine/` — Portable C++23 Bangla typing engine (`Unicode`, `Dictionary`, `BornoPhonetic`, `AvroPhonetic`, `KhiproEngine`, `FixedLayouts`, `ImeEngine`).
- `src/tsf/` — Windows x64 TSF/COM DLL (`SubornoTSF.dll`).
- `src/app/` — Native Win32 tray & control panel host (`Suborno.exe`).
- `assets/` — Auto-correct dictionary (`ac.json`), Khipro MIM spec (`bn-khipro.mim`), Noto Sans Bengali font and OFL license, and layout `.ico` icons.
- `tests/` — C++23 unit, regression, and golden corpus test suite (`23` test cases).
- `.github/workflows/` — GitHub Actions CI/CD pipelines (`ci-build-and-test.yml`, `release.yml`) for Linux C++23, Windows x64 MSVC C++23, COM/TSF export checks, and Inno Setup verification.
- `installer/windows/suborno_installer.iss` — Inno Setup 6 production installer script (`Suborno-Setup-x64.exe`).
- `scripts/` — Windows build/installer batch scripts and Linux engine test runner.
- `docs/` — Architecture, upstream audit, build, installation, Inno Setup, keyboard layouts, testing, and release documentation.

## Documentation Index

- [Architecture](docs/ARCHITECTURE.md)
- [Upstream Audit (BornoTSF)](docs/UPSTREAM_AUDIT.md)
- [License & Attribution Compliance](docs/LICENSE_COMPLIANCE.md)
- [Building from Source](docs/BUILDING.md)
- [Installation Guide](docs/INSTALLATION.md)
- [Uninstallation Guide](docs/UNINSTALLATION.md)
- [Inno Setup Packaging](docs/INNO_SETUP.md)
- [Keyboard Layouts & Shortcuts](docs/KEYBOARD_LAYOUTS.md)
- [Testing & Verification](docs/TESTING.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [Release Process](docs/RELEASE_PROCESS.md)

## Quick Build (Windows 10/11 x64)

Run from a Windows x64 Command Prompt (or Developer Command Prompt):

```bat
scripts\build_windows.bat
scripts\build_installer.bat
```

## Quick Engine Test (Linux / Cross-Platform C++23)

```bash
bash scripts/run_tests.sh
```

> **Note**: Windows binaries (`Suborno.exe`, `SubornoTSF.dll`) and `Suborno-Setup-x64.exe` require Windows 10/11 x64 with MSVC, Windows SDK, and Inno Setup 6 (`ISCC.exe`) and are built/tested automatically via `.github/workflows/ci-build-and-test.yml`.
