# Suborno IME

Native 64-bit Windows Bangla Input Method Editor (IME) written in **C++23**, **Windows Text Services Framework (TSF/COM)**, and **Win32 UI**, packaged with **Inno Setup** (`Suborno-Setup-x64.exe`).

> Derived from [BornoTSF](https://github.com/JayedAhsan/BornoTSF) and licensed under **GNU GPL v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE.md](LICENSE.md) and [docs/LICENSE_COMPLIANCE.md](docs/LICENSE_COMPLIANCE.md).

## Features

- **Native Windows TSF Architecture**: No Electron, browser runtime, global keyboard hook, or background web service. Registers five selectable Suborno input profiles under **Bangla (Bangladesh)** (`0x0845`): Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat. Each profile uses the built-in English (US) keyboard layout (`00000409`) as its substitute. Suborno does not install a Bengali Windows language pack or add hidden English (`0x0409`) profile aliases.
  - `SubornoTSF.dll` — In-process x64 COM/TSF Text Input Processor (`ITfTextInputProcessorEx`, `ITfKeyEventSink`, `ITfCompositionSink`, `ITfDisplayAttributeProvider`, Language Bar integration, Per-Monitor DPI-aware Candidate Window).
  - `Suborno.exe` — Native Win32 tray host and settings/keymap/about control panel (`--tray`, `--settings`, `--about`, `--quit`).
- **Five Bangla Keyboard Layouts**:
  1. **Borno Phonetic** (`Ctrl+Alt+B` toggle, autocorrect via `assets/dictionaries/ac.json`, escape via `\`).
  2. **Avro Phonetic** (full syllable & conjunct transliteration, autocorrect via `ac.json`, zero external dependencies).
  3. **Khipro** (full compositional M17N engine powered by `assets/layouts/bn-khipro.mim`).
  4. **National (Jatiyo)** (both **Normal** Unicode order and **Traditional** pre-base kar order, including multi-consonant conjuncts).
  5. **Probhat** (both **Normal** and **Traditional** kar order).
- **Safe Editing & Composition**: Switching layouts or toggling Bangla/English (`Ctrl+Alt+B`), losing focus, or deactivating TSF safely commits active composition text without text corruption.
- **Bundled Bengali Font**: Noto Sans Bengali is installed as a Windows font from its SIL Open Font License bundle; it is not a Windows language pack.
- **Zero `System32` Pollution**: Application binaries and application assets remain inside `{app}` (`C:\Program Files\Suborno`); the shared font is installed in Windows Fonts and the TSF DLL is registered cleanly via 64-bit COM.

## Windows TSF Input Profile

Suborno follows BornoTSF's profile identity: its five TSF profiles use **Bangla (Bangladesh)** LANGID `0x0845`. Their substitute keyboard is the existing built-in English (US) keyboard layout `00000409`; this is a keyboard-layout mapping, not an English TSF profile alias.

The Windows user input-language list must contain **Bangla (Bangladesh)** (`bn-BD`) and the Windows input selector must select **Bangla (Bangladesh) → Suborno** before Suborno can receive keystrokes. Windows' built-in Bangla input-locale mapping is `0845:00000445`; Suborno's own TSF profile uses the built-in US keyboard `00000409` as its substitute. These are separate identifiers. With an unrelated input language such as English (US) currently selected, Windows TSF will not immediately activate a Bengali `0x0845` profile. Suborno does not create hidden `0x0409` aliases to bypass that Windows behavior. The Top Bar chooses the internal Suborno layout after the Bengali TSF profile is active.
 
Adding `bn-BD` to the Windows user input-language list is a Windows user setting, not a Suborno installer action. Suborno Setup does not edit that list, change the display language, or invoke a language-pack installation.

The installer does **not** install a Bengali language pack, change the Windows display language, or modify the user's preferred-language list.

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
