# Implementation Plan — Suborno IME

| Phase | Scope | Target Artifacts | Execution Status |
|---|---|---|---|
| 1-4 | Workspace, Environment, BornoTSF & License Audit | `docs/UPSTREAM_AUDIT.md`, `docs/LICENSE_COMPLIANCE.md`, `docs/ARCHITECTURE.md`, `LICENSE.md` | PASS |
| 5-8 | Portable C++20 Bangla Engine, Layouts & Unicode | `src/engine/*`, `assets/dictionaries/ac.json`, `assets/layouts/bn-khipro.mim` | IN PROGRESS |
| 9-11 | Windows TSF DLL (`SubornoTSF.dll`) & Native Win32 Host (`Suborno.exe`) | `src/tsf/*`, `src/app/*` | PENDING |
| 12 | Inno Setup x64 Installer & Build Scripts | `installer/windows/suborno_installer.iss`, `CMakeLists.txt`, `CMakePresets.json`, `scripts/*` | PENDING |
| 13 | Automated C++20 Unit & Golden Corpus Regression Tests | `tests/*` compiled and executed via `g++ -std=c++20` | PENDING |
| 14-18 | Windows MSVC Build, ISCC Compilation & Live Windows 10/11 VM Testing | `Suborno.exe`, `SubornoTSF.dll`, `Suborno-Setup-x64.exe` | BLOCKED (Linux-only container; no MSVC/Windows SDK/ISCC/Windows VM) |
