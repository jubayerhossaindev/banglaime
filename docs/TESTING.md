# Testing & Verification

Suborno IME verification is split into portable engine tests and Windows-only integration tests. Source implementation is not treated as runtime proof.

## Latest recorded automated evidence

### Linux C++23 engine and regression suite

- Workflow: GitHub Actions run #1, Linux C++23 Engine & Regression Tests.
- Compiler: GCC 13.3.0 with C++23, -Wall -Wextra -Wpedantic -Werror.
- CMake: 3.31.6.
- CTest: 1/1 target passed.
- Internal test summary: Total=23 Passed=23 Failed=0.
- Direct bash scripts/run_tests.sh: 23 passed, 0 failed.
- Asset-load and transliteration timings are runner-specific observations, not performance guarantees.

### Windows x64 integration

- Workflow: GitHub Actions run #1, Windows x64 C++23 Build, COM/TSF, GUI & Installer Tests.
- Result: FAILED during native build.
- Root cause: src/tsf/Register.cpp declared Windows SDK external GUID values in a constexpr std::array, causing MSVC C2131.
- Additional issue: NOMINMAX was defined by both CMake and Private.h.
- Corrective commits were pushed to main; a fresh CI run is required to verify them.
- The initial failure occurred before COM exports, tray smoke tests, installer compilation, install, or uninstall checks.

## Release gates

| Gate | Required evidence | Current status |
|---|---|---|
| Linux C++23 engine tests | 23/23 CI tests | PASS (run #1) |
| Windows x64 strict build | MSVC C++23 /W4 /WX | Pending rerun after fix |
| Windows CTest | CTest success | Pending |
| COM DLL exports | Four required exports verified by dumpbin | Pending |
| Tray lifecycle | --tray starts and --quit exits | Pending |
| Installer compilation | Suborno-Setup-x64.exe + SHA-256 | Pending |
| Silent installation | Required binaries and assets deployed | Pending |
| COM/TSF registration | CLSID and five language profiles verified | Pending |
| Silent uninstall | COM/TSF registrations removed safely | Pending |
| Interactive typing | Notepad, Word, browser and VS Code, all layouts | Pending; requires interactive Windows desktop |
| DPI/accessibility | Mixed-DPI, UI Automation, keyboard-only checks | Pending; requires interactive Windows desktop |

A process smoke test on a hosted runner does not replace real interactive typing validation. Production sign-off requires recorded evidence for every release gate.
