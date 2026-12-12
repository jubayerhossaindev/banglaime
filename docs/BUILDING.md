# Building Suborno IME

## 1. Windows x64 Production Build (Suborno.exe + SubornoTSF.dll + Installer)

### Prerequisites (Windows 10/11 x64)
- **Visual Studio 2022** (or Build Tools) with **Desktop development with C++** (MSVC v143+, C++23 support)
- **Windows 10/11 SDK** (10.0.17763.0 or newer, providing windows.h, msctf.h, ctffunc.h)
- **CMake 3.24+** and **Ninja** (bundled with Visual Studio CMake Tools)
- **Inno Setup 6.x** (ISCC.exe) for building Suborno-Setup-x64.exe

### MSVC Runtime Policy

All MSVC targets use the statically linked runtime: **/MT for Release** and **/MTd for Debug**. CMake policy **CMP0091=NEW** is set before project(), and **CMAKE_MSVC_RUNTIME_LIBRARY** initializes every target consistently, including the typing engine, host application, TSF DLL, and test targets.

The Windows staging step inspects both **Suborno.exe** and **SubornoTSF.dll** with **dumpbin /DEPENDENTS** and **dumpbin /IMPORTS**. The build fails if either binary imports dynamic MSVC/UCRT runtime DLLs, including release and debug variants such as MSVCP140.dll, MSVCP140D.dll, VCRUNTIME140.dll, VCRUNTIME140_1.dll, and ucrtbase.dll.

The installer does not install or require the Microsoft Visual C++ Redistributable for these binaries. Windows system DLLs remain normal operating-system dependencies; static CRT linking does not bundle or replace Windows itself.

### Build Binaries & Run Tests (Command Prompt / CMD)

~~~bat
scripts\build_windows.bat
~~~

build_windows.bat automatically locates MSVC (vcvars64.bat via vswhere.exe if needed), performs a fresh CMake configure, builds the Windows x64 Release targets, runs CTest, stages release files into dist\staging-x64\, and verifies both shipped binaries contain no dynamic MSVC/UCRT runtime imports.

The fresh configure removes any stale CMake cache from an earlier /MD build before producing the static /MT binaries.

### Build Inno Setup Installer (Suborno-Setup-x64.exe)

~~~bat
scripts\build_installer.bat
~~~

This runs build_windows.bat, compiles installer\windows\suborno_installer.iss with ISCC.exe, outputs dist\installer\Suborno-Setup-x64.exe, and prints its SHA-256 checksum via certutil -hashfile.

### Direct CMake Commands (Manual Control)

~~~bat
cmake --fresh -S . -B build\win-x64-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build\win-x64-release --parallel
ctest --test-dir build\win-x64-release --output-on-failure
~~~

## 2. Linux Portable C++23 Engine & Test Build

The portable C++23 typing engine (src/engine/) and automated test suite (tests/) build and run on Linux without Windows headers:

~~~bash
bash scripts/run_tests.sh
~~~

Equivalent direct g++ command:

~~~bash
mkdir -p build/linux && g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror -D'SUBORNO_ASSETS_DIR="$(pwd)/assets"' -Isrc src/engine/Unicode.cpp src/engine/Dictionary.cpp src/engine/BornoPhonetic.cpp src/engine/AvroPhonetic.cpp src/engine/KhiproEngine.cpp src/engine/FixedLayouts.cpp src/engine/ImeEngine.cpp tests/test_main.cpp tests/test_unicode.cpp tests/test_borno_phonetic.cpp tests/test_avro_phonetic.cpp tests/test_khipro.cpp tests/test_fixed_layouts.cpp tests/test_ime_engine.cpp tests/test_golden_corpus.cpp -o build/linux/suborno_tests && ./build/linux/suborno_tests
~~~

## 3. Environment Status Note

In a Linux-only container without MSVC, Windows SDK, or ISCC.exe, building Suborno.exe, SubornoTSF.dll, and Suborno-Setup-x64.exe is **BLOCKED** until executed on a Windows x64 build host or GitHub Actions windows-latest runner.
