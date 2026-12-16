# Suborno IME

Suborno is a native Windows Bangla input method built with C++23, the Windows Text Services Framework (TSF), and a Win32 desktop host. It provides five layouts: Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.

The five TSF profiles are registered under the existing **English (United States)** language identity (`LANGID 0x0409`). Suborno does not install a Bengali Windows language pack or use a global keyboard hook. Choose a layout from the Suborno Top Bar, tray menu, or Suborno Language Bar item; use `Ctrl + Alt + B` to toggle Bangla typing and English passthrough.

## Architecture

The root CMake project is the canonical build:

- `src/core/` — portable C++23 typing engine, phonetic transliteration, fixed layouts, composition, Unicode and Bengali processing.
- `src/application/` — application commands, configuration and input/layout services.
- `src/infrastructure/` — configuration storage, dictionary loading, logging and diagnostics.
- `src/presentation/windows/` — shared native Windows presentation primitives.
- `src/platform/windows/` — Windows integration, registry/COM support and TSF implementation.
- `apps/desktop/` — `Suborno.exe` Win32 desktop host, Top Bar, tray menu, settings, on-screen keyboard, layout editor and related UI.
- `apps/diagnostics/` — native diagnostics executable.
- `resources/` — dictionaries, layout data, fonts, icons, images and other runtime assets.
- `tests/` — unit, integration, layout, architecture, Windows TSF and test-only upstream differential tests. The pinned upstream reference parsers remain test-only and are not linked into the production executable.
- `installer/windows/` — Inno Setup x64 installer definition.
- `cmake/` and `.github/workflows/` — compiler policy, build configuration, analysis, security and Windows/Linux verification.

## Build and test

### Portable engine (Linux, GCC or Clang)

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
cmake -S . -B build/linux-sanitized -G Ninja -DCMAKE_BUILD_TYPE=Debug \\
  -DSUBORNO_ENABLE_SANITIZERS=ON
cmake --build build/linux-sanitized --parallel
ctest --test-dir build/linux-sanitized --output-on-failure
```

### Windows x64 release

Requirements: Windows 10/11 x64, Visual Studio Build Tools with MSVC C++23 and Windows SDK, CMake 3.25+, Ninja, and Inno Setup 6.

```bat
scripts\build_windows.bat
scripts\build_installer.bat
```

The build creates the x64 `Suborno.exe` and TSF server DLL, runs CTest, stages binaries and runtime assets under `dist\\staging-x64`, and creates `dist\\installer\\Suborno-Setup-x64.exe`. The installer registers the versioned TSF server (currently `SubornoTSF-1.0.8.dll`) and requires the current Windows user to have English (United States) with the standard US keyboard configured. The MSVC runtime is statically linked.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Build instructions](docs/BUILDING.md)
- [Keyboard layouts and shortcuts](docs/KEYBOARD_LAYOUTS.md)
- [Installation](docs/INSTALLATION.md) and [uninstallation](docs/UNINSTALLATION.md)
- [Testing and verification](docs/TESTING.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [License and attribution](docs/LICENSE_COMPLIANCE.md)
- [Release process](docs/RELEASE_PROCESS.md)

## Licensing

Suborno is distributed under GPL-3.0-or-later. See [LICENSE](LICENSE) and the [third-party notices](LICENSES/THIRD_PARTY_NOTICES.md).
