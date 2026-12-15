# Suborno IME

Suborno is a native Windows Bangla input method built around a portable C++23 typing engine, Windows Text Services Framework (TSF), and a Win32 tray/settings host. It provides Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat layouts.

The application does not install a Bengali Windows language pack or use a global keyboard hook. Its TSF profiles are registered under the existing English (United States) language (`0x0409`). See the [installation guide](docs/INSTALLATION.md) for the required US keyboard setup.

## Components

- `engine/include/suborno/engine/`, `engine/src/` — portable transliteration, Unicode, dictionary, layout, and composition logic.
- `platform/windows/tsf/` — Windows TSF/COM input processor, profile registration, and shared TSF support target.
- `apps/desktop/` — native Win32 tray host and settings, keyboard, and about windows.
- `resources/` — dictionaries, keyboard layouts, fonts, licenses, and icons.
- `tests/` — portable C++23 unit/golden tests and Windows TSF integration tests.
- `installer/windows/` — Inno Setup installer definition.
- `.github/workflows/` — Linux C++23, Windows x64, installer, and desktop E2E CI.

The root CMake project is the canonical C++23 build. Separate legacy Borno Lite VB.NET and BornoTSF Visual Studio project files are preserved at the repository root; they are not used by the root CMake build or current CI workflow and are not interchangeable with the current implementation.

## Build and test

### Portable engine (Linux, GCC or Clang)

Requirements: CMake 3.25+, a C++23-capable GCC/Clang, and Ninja.

```sh
cmake --preset linux-tests-release
cmake --build --preset linux-tests-release --parallel
ctest --preset linux-tests-release --output-on-failure
bash scripts/run_tests.sh
```

Run the C++ engine suite with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
cmake -S . -B build/tests -DCMAKE_BUILD_TYPE=Debug \
  -DSUBORNO_ENABLE_SANITIZERS=ON
cmake --build build/tests --parallel
ctest --test-dir build/tests --output-on-failure
```

The Khipro-port and phonetic-layout regressions are included in the root CTest suite. They can also be configured standalone from `tests/portable-layout/`.

### Windows x64 release

Requirements: Windows 10/11 x64, supported Visual Studio Stable Build Tools with MSVC C++23 and Windows SDK, CMake 3.25+, Ninja, and Inno Setup 6.

```bat
scripts\build_windows.bat
scripts\build_installer.bat
```

This builds the x64 `Suborno.exe` and `SubornoTSF.dll`, runs CTest, stages runtime assets under `dist\staging-x64`, and builds `dist\installer\Suborno-Setup-x64.exe`. The installer requires the current Windows user to have English (United States) and the standard US keyboard configured.

For a runtime-only CMake build without test targets, configure with `-DBUILD_TESTING=OFF`.

## Architecture and documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Build instructions](docs/BUILDING.md)
- [Keyboard layouts and shortcuts](docs/KEYBOARD_LAYOUTS.md)
- [Installation](docs/INSTALLATION.md) and [uninstallation](docs/UNINSTALLATION.md)
- [Testing and verification](docs/TESTING.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [License and attribution](docs/LICENSE_COMPLIANCE.md)
- [Release process](docs/RELEASE_PROCESS.md)
- [Bangla architecture audit](docs/audit/FINAL-AUDIT-REPORT.md)
- [Bangla implementation report](docs/implementation/FINAL-IMPLEMENTATION-REPORT.md)

## Licensing

Suborno is distributed under GPL-3.0-or-later. See [LICENSE.md](LICENSE.md) and the [license compliance notes](docs/LICENSE_COMPLIANCE.md).
