# Building Suborno IME

## 1. Windows x64 Production Build (`Suborno.exe` + `SubornoTSF.dll` + Installer)

### Prerequisites (Windows 10/11 x64)
- **Visual Studio 2022** (or Build Tools) with **Desktop development with C++** (`MSVC v143+`, C++23 support)
- **Windows 10/11 SDK** (10.0.17763.0 or newer, providing `windows.h`, `msctf.h`, `ctffunc.h`)
- **CMake 3.24+** and **Ninja** (bundled with Visual Studio CMake Tools)
- **Inno Setup 6.x** (`ISCC.exe`) for building `Suborno-Setup-x64.exe`

### MSVC Runtime Policy

All MSVC targets use the statically linked runtime: **`/MT` for Release** and **`/MTd` for Debug**. This is configured before `project()` with CMake policy `CMP0091=NEW`, so the policy applies consistently to the typing engine, host application, TSF DLL, and test targets.

The Windows staging step inspects both `Suborno.exe` and `SubornoTSF.dll` with `dumpbin /DEPENDENTS` and `dumpbin /IMPORTS`. The build fails if either binary imports the dynamic MSVC/UCRT runtime DLL families, including `MSVCP140.dll`, `VCRUNTIME140.dll`, or `VCRUNTIME140_1.dll`.

For the supported Windows 10/11 target, the installer does not install or require the Microsoft Visual C++ Redistributable. Windows system DLLs remain normal operating-system dependencies; static CRT linking does not bundle or replace Windows itself.

### Build Binaries & Run Tests (Command Prompt / CMD)

```bat
scripts\\build_windows.bat
```

`build_windows.bat` automatically locates MSVC (`vcvars64.bat` via `vswhere.exe` if needed), runs:

1. `cmake --preset windows-x64-release`
2. `cmake --build --preset windows-x64-release`
3. `ctest --test-dir build\\win-x64-release --output-on-failure`
4. Stages release outputs into `dist\\staging-x64\\`:
   - `Suborno.exe`
   - `SubornoTSF.dll`
   - `LICENSE.md`
   - `assets\\dictionaries\\ac.json`
   - `assets\\layouts\\bn-khipro.mim`
   - `assets\\icons\\*.ico`
5. Verifies both shipped binaries contain no dynamic MSVC/UCRT runtime imports.

### Build Inno Setup Installer (`Suborno-Setup-x64.exe`)

```bat
scripts\\build_installer.bat
```

This runs `build_windows.bat`, compiles `installer\\windows\\suborno_installer.iss` with `ISCC.exe`, outputs `dist\\installer\\Suborno-Setup-x64.exe`, and prints its SHA-256 checksum via `certutil -hashfile`.

### Direct CMake Commands (Manual Control)

```bat
cmake -B build\\win-x64-release -G "Visual Studio 17 2022" -A x64 -DCMAKE_MSVC_RUNTIME_LIBRARY="MultiThreaded$<$<CONFIG:Debug>:Debug>"
cmake --build build\\win-x64-release --config Release
ctest --test-dir build\\win-x64-release -C Release --output-on-failure
```

## 2. Linux Portable C++23 Engine & Test Build

The portable C++23 typing engine (`src/engine/`) and automated test suite (`tests/`) build and run on Linux without Windows headers:

```bash
bash scripts/run_tests.sh
```

Direct `g++` equivalent:

```bash
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror \\
  -DSUBORNO_ASSETS_DIR=\\\"$(pwd)/assets\\\" \\
  -Isrc \\
  src/engine/*.cpp tests/*.cpp \\
  -o build/suborno_tests && ./build/suborno_tests
```

## 3. Environment Status Note

In a Linux-only container without MSVC, Windows SDK, or `ISCC.exe`, building `Suborno.exe`, `SubornoTSF.dll`, and `Suborno-Setup-x64.exe` is **BLOCKED** until executed on a Windows x64 build host or GitHub Actions `windows-latest` runner.
