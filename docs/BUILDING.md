# Building Suborno IME

## 1. Windows x64 Production Build (Suborno.exe + SubornoIME.dll + Installer)

### Prerequisites (Windows 10/11 x64)

- **Supported Visual Studio Stable Build Tools** with the C++ workload and a C++23-capable MSVC toolset (the legacy `.vcxproj` separately specifies v145).
- **Windows SDK 10.0.28000** (or another validated supported SDK), providing Windows, TSF and COM headers/libraries.
- **CMake 3.25+** and **Ninja**.

### MSVC Runtime Policy

All MSVC targets use the statically linked runtime: **/MT for Release** and **/MTd for Debug**. CMake policy **CMP0091=NEW** is set before project(), and **CMAKE_MSVC_RUNTIME_LIBRARY** initializes every target consistently, including the typing engine, host application, TSF DLL, and test targets.

The Windows staging step inspects both **Suborno.exe** and **SubornoIME.dll** with **dumpbin /DEPENDENTS** and **dumpbin /IMPORTS**. The build fails if either binary imports dynamic MSVC/UCRT runtime DLLs, including release and debug variants such as MSVCP140.dll, MSVCP140D.dll, VCRUNTIME140.dll, VCRUNTIME140_1.dll, and ucrtbase.dll.

The installer does not install or require the Microsoft Visual C++ Redistributable for these binaries. Windows system DLLs remain normal operating-system dependencies; static CRT linking does not bundle or replace Windows itself.

### Build Binaries & Run Tests (Command Prompt / CMD)

~~~bat
scripts\build_windows.bat
~~~

build_windows.bat automatically locates MSVC (vcvars64.bat via vswhere.exe if needed), performs a fresh CMake configure, builds the Windows x64 Release targets, runs CTest, stages release files into dist\staging-x64\, and verifies both shipped binaries contain no dynamic MSVC/UCRT runtime imports.

The fresh configure removes any stale CMake cache from an earlier /MD build before producing the static /MT binaries.

### Build full custom native installer (Suborno-Setup-x64.exe)

~~~bat
powershell -ExecutionPolicy Bypass -File scripts\build_installer.ps1
~~~

After build_windows.bat stages the payload, Suborno's own suborno_payload_pack appends the checksummed payload archive to SubornoSetup.exe, verifies it with --verify-payload, checks static-CRT imports, outputs dist\installer\Suborno-Setup-x64.exe, and prints its SHA-256. No third-party installer compiler is used.

### CMake Presets

~~~bat
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release --parallel
ctest --preset windows-x64-release --output-on-failure
~~~

Set `-DBUILD_TESTING=OFF` when configuring a runtime-only build without unit and TSF test targets. CI and developer verification use the default `BUILD_TESTING=ON`.

## 2. Linux Portable C++23 Engine & Test Build

The portable C++23 typing engine (`src/core/`) and the full portable regression suite build and run on Linux without Windows headers:

~~~bash
bash scripts/run_tests.sh
~~~

The direct compiler command is maintained in `scripts/run_tests.sh`. Root CTest also includes the Khipro-port and phonetic-layout regressions from `tests/portable-layout/`; they can be built independently from that directory.

The root CMake project also provides Linux GCC/Clang sanitizer and coverage configurations:

~~~bash
cmake -S . -B build/tests -DCMAKE_BUILD_TYPE=Debug -DSUBORNO_ENABLE_SANITIZERS=ON
cmake --build build/tests --parallel
ctest --test-dir build/tests --output-on-failure

cmake -S . -B build/tests -DCMAKE_BUILD_TYPE=Debug -DSUBORNO_ENABLE_COVERAGE=ON
cmake --build build/tests --parallel
ctest --test-dir build/tests --output-on-failure
gcovr --root . --filter 'src/core/' --print-summary
~~~

## 3. Environment Status Note

In a Linux-only container without MSVC or Windows SDK, building Suborno.exe, SubornoIME.dll, and Suborno-Setup-x64.exe is **BLOCKED** until executed on a Windows x64 build host or GitHub Actions windows-latest runner.
