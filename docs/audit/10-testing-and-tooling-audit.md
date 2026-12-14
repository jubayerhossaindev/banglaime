# 10 — Testing & Tooling Audit

## Existing coverage

- `tests/test_*`: portable engine Unicode, Borno/Avro/Khipro/fixed layouts, settings, golden corpus; custom framework.
- `tests/windows_tsf_*`: input smoke, profile activation, unregister-failure injection.
- `tests/CMakeLists.txt`: separate Khipro-port and phonetic-layout test project.
- CI: Ubuntu C++23 Release, direct `g++`, ASan/UBSan, gcovr; Windows x64 build/COM exports, installer negative precondition test, TSF typing and install/uninstall E2E.
- Previous remote run 49281838462 passed its four jobs on commit `521c2e3`; it predates uncommitted changes and is not evidence for the current snapshot.

## Gaps

- Unit and portable-layout test graphs are separate; root CTest does not discover the second project.
- No VB.NET build/test job; missing runtime DLL also unresolved.
- No clang-format, clang-tidy, Doxygen, managed static analysis, dependency/license automation or supported compiler matrix.
- Windows tests require an actual Windows runner and TSF host; Linux run cannot verify COM/installer.
- ASan run had one flaky timing assertion; isolate functional and performance checks.

## Verification snapshot before migration

Observed earlier: Release CTest pass, direct suite 24/24, standalone portable layouts 2/2, coverage CTest pass. Concurrent ASan run 23/24 because the performance threshold exceeded (583.95 μs vs 500 μs); no memory report. New implementation must rerun tests from a clean build directory. Windows and VB verification **Not Verified**.

## Quality gates to add

`clang-format --dry-run --Werror`, clang-tidy on canonical native sources, sanitizer job isolated from performance measurement, one root CTest discoverable suite, .NET build only if managed app is retained, and Windows clean-install/upgrade/uninstall/typing tests.

