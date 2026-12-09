# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Latest recorded automated evidence

### GitHub Actions run #16

- Commit: 37ae03e7033ada7b8bd57543727f35386fd10bd2
- Overall result: SUCCESS.
- Linux C++23: GCC 13.3.0, CMake 3.31.6, -Wall -Wextra -Wpedantic -Werror; CTest passed and the direct test script completed successfully. Internal suite: 23/23.
- Windows x64: MSVC 19.52, /W4 /WX; native engine, SubornoTSF.dll and Suborno.exe compiled and linked; Windows CTest passed.
- COM export verification: DllCanUnloadNow, DllGetClassObject, DllRegisterServer and DllUnregisterServer passed.
- Tray host lifecycle: --tray startup and --quit shutdown passed.
- Inno Setup 6 produced Suborno-Setup-x64.exe.
- Silent install, installed-file checks, COM registration, the Borno Phonetic TSF profile, app lifecycle and silent uninstall passed.
- Windows CI artifact sizes: installer 1,805,136 bytes; staged binaries 511,913 bytes.

## Additional production hardening in the next CI run

- Moved RegisterWindowMessageW out of DllMain so User32 is not called under the Windows loader lock.
- Installer and CI verification now check all five TSF profile registration keys and confirm the COM InProcServer32 path points to the installed DLL.
- The next CI run must pass before this expanded verification is marked PASS.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | 23/23 | PASS (run #16) |
| Windows x64 strict build | MSVC C++23 /W4 /WX | PASS (run #16) |
| Windows CTest | CTest success | PASS (run #16) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #16) |
| Tray lifecycle | --tray starts and --quit exits | PASS (run #16) |
| Installer compilation | Suborno-Setup-x64.exe generated | PASS (run #16) |
| Silent installation and file deployment | Required binaries and assets exist | PASS (run #16) |
| COM registration | CLSID, Borno profile and InProcServer32 registered | PASS (run #16); all five profile checks pending expanded run |
| Silent uninstall | Borno profile removed | PASS (run #16); all five profile and COM cleanup checks pending expanded run |
| Interactive typing | Notepad, Word, browser and VS Code across all layouts | BLOCKED: requires an interactive Windows desktop |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | BLOCKED: requires an interactive Windows desktop |
| Upgrade/rollback matrix | Upgrade over previous release and forced registration failure rollback | Pending dedicated Windows tests |

A hosted-runner process smoke test does not prove correct keyboard input in real editor applications. Production sign-off requires interactive typing, accessibility, DPI, upgrade and rollback evidence in addition to CI.

