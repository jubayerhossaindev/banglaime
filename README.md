# Suborno IME

Native Windows Bangla typing engine and Win32 application shell, written in **C++23** and packaged with **Inno Setup** (`Suborno-Setup-x64.exe`). The Windows build deliberately keeps the system input list unchanged and does not add a Suborno keyboard entry.

> Derived from [BornoTSF](https://github.com/JayedAhsan/BornoTSF) and licensed under **GNU GPL v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE.md](LICENSE.md) and [docs/LICENSE_COMPLIANCE.md](docs/LICENSE_COMPLIANCE.md).

## Features

- **English-only Windows input list**: Suborno does not register a TSF keyboard profile or the Windows keyboard category. The Windows input switcher therefore keeps only the keyboard layouts already installed in Windows (for example, **English (United States) — US keyboard**). No Bengali Windows language pack or extra Suborno input entry is added.
- **Native Win32 application shell**: `Suborno.exe` provides the system tray, settings, keymap and about/control windows (`--tray`, `--settings`, `--quit`).
- **Portable Bangla typing engine**: The C++23 engine retains Borno Phonetic, Avro, Khipro, National (Jatiyo) and Probhat mappings for its unit/regression tests. These engine layouts are not installed as selectable Windows keyboards and do not convert keystrokes in external applications in this English-only build.
- **Clean deployment**: All binaries and assets remain inside `{app}` (`C:\Program Files\Suborno`); no files are copied to `System32` or `SysWOW64`.

## Project Structure

- `src/engine/` — Portable C++23 Bangla typing engine (`Unicode`, `Dictionary`, `BornoPhonetic`, `AvroPhonetic`, `KhiproEngine`, `FixedLayouts`, `ImeEngine`).
- `src/tsf/` — Windows x64 TSF/COM DLL (`SubornoTSF.dll`).
- `src/app/` — Native Win32 tray & control panel host (`Suborno.exe`).
- `assets/` — Auto-correct dictionary (`ac.json`), Khipro MIM spec (`bn-khipro.mim`), and layout `.ico` icons.
- `tests/` — C++23 unit, regression, and golden corpus test suite (`31` CTest cases and `31` standalone direct strict-verification checks).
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
