# Suborno IME

Native 64-bit Windows Bangla Input Method Editor (IME) written in **C++23** and **Win32**, packaged with **Inno Setup** (`Suborno-Setup-x64.exe`).

> Derived from [BornoTSF](https://github.com/JayedAhsan/BornoTSF) and licensed under **GNU GPL v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE.md](LICENSE.md) and [docs/LICENSE_COMPLIANCE.md](docs/LICENSE_COMPLIANCE.md).

## Features

- **Desktop-wide Bengali typing**: The running `Suborno.exe` host uses an application-owned low-level Windows keyboard hook and Unicode input to type in regular desktop applications. It does not register a TSF text service or Windows language profile and does not add a Suborno language-bar item. No Bengali Windows language pack, browser extension, driver, or third-party runtime is required. Suborno must remain running in the tray; protected secure-desktop surfaces and elevated apps are not guaranteed.
  - `Suborno.exe` — Native Win32 tray host, Top Bar, keyboard hook, and settings/keymap/about control panel (`--tray`, `--settings`, `--quit`).
  - `SubornoTSF.dll` — Retained only to remove legacy COM/TSF registration during install/uninstall; the installer does not register it.
- **Five Bangla Keyboard Layouts**:
  1. **Borno Phonetic** (autocorrect via `assets/dictionaries/ac.json`, escape via `\`).
  2. **Avro Phonetic** (full syllable & conjunct transliteration, autocorrect via `ac.json`, zero external dependencies).
  3. **Khipro** (full compositional M17N engine powered by `assets/layouts/bn-khipro.mim`).
  4. **National (Jatiyo)** (both **Normal** Unicode order and **Traditional** pre-base kar order, including multi-consonant conjuncts).
  5. **Probhat** (both **Normal** and **Traditional** kar order).
- **Safe Editing & Composition**: Switching layouts or toggling Bangla/English (configurable shortcut, default `F10`), changing focus, and editing active composition are handled by the running app.
- **Bundled Bengali Font**: Noto Sans Bengali is installed as a Windows font from its SIL Open Font License bundle; it is not a Windows language pack.
- **No Bengali OS language setup**: Suborno does not install a Bengali language pack or change the Windows display language. Its own bundled font is installed for Bengali text rendering.

Windows controls the visibility of its own taskbar input indicator. Suborno adds no input profile or language-bar item, but cannot hide an `ENG` indicator that Windows displays because of the machine's existing input methods or taskbar settings.

## Windows Language Prerequisite

Before installing, the current Windows user must have **English (United States)** (`en-US`, LANGID `0x0409`) in the Windows language list with the standard US keyboard input method (`0409:00000409`). The installer checks both conditions and blocks installation, including silent installation, when either is missing.

The installer requires **English (United States)** and the standard US keyboard in the current user's language list. This does not require English to be the Windows display language. Suborno does not change the display language or add a Bengali language pack.

## Project Structure

- `src/engine/` — Portable C++23 Bangla typing engine (`Unicode`, `Dictionary`, `BornoPhonetic`, `AvroPhonetic`, `KhiproEngine`, `FixedLayouts`, `ImeEngine`).
- `src/tsf/` — Legacy Windows TSF/COM DLL, retained to clean up previous registrations (`SubornoTSF.dll`).
- `src/app/` — Native Win32 tray & control panel host (`Suborno.exe`).
- `assets/` — Auto-correct dictionary (`ac.json`), Khipro MIM spec (`bn-khipro.mim`), Noto Sans Bengali font and OFL license, and layout `.ico` icons.
- `tests/` — C++23 unit, regression, and golden corpus test suite (`23` test cases).
- `.github/workflows/` — GitHub Actions CI/CD pipelines (`ci-build-and-test.yml`, `release.yml`) for Linux C++23, Windows x64 MSVC C++23, desktop typing, taskbar screenshots, and Inno Setup verification.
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
