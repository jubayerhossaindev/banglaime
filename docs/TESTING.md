# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Latest recorded automated evidence

### GitHub Actions run #19

- Commit: d66252cfa00096a3f48e3640bba41cc83f67ad13.
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0, CMake 3.31.6, -Wall -Wextra -Wpedantic -Werror; CTest and direct test script passed, 23/23.
- Windows x64: MSVC C++23 /W4 /WX; native engine, SubornoTSF.dll, Suborno.exe and Windows CTest passed.
- COM exports, tray --tray/--quit lifecycle, Inno Setup compilation, silent install, all five TSF profile registrations, exact COM server path, app lifecycle, COM/profile removal, and artifact upload passed.
- Artifacts: Suborno-Setup-x64.exe and x64 staged binaries.

### Additional TSF hardening included in run #19

- COM class factory access is protected until QueryInterface takes its reference, preventing a concurrent unload from invalidating the factory pointer.
- EditSession owns an AddRef'd ITfContext for the full asynchronous edit-session lifetime.
- Composition text changes are applied to the TSF text store before the engine commits or changes its raw-key state.
- Failed text-store updates preserve or restore the previous engine composition instead of silently dropping input.
- COM interface acquisition, composition setup, and text edit sink registration clean up partial failures and propagate primary HRESULT failures.

## English-only Windows installation

- TSF language ID: English (United States), 0x0409.
- The five Suborno profiles are registered under the user's existing English input language.
- The installer and CI verify all five profile registry keys under 0x0409 and remove them on uninstall.
- A separate Bengali Windows language pack is not required. Interactive Language Bar selection and real-editor typing still require desktop acceptance testing.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | 23/23 | PASS (run #19) |
| Windows x64 strict build | MSVC C++23 /W4 /WX | PASS (run #19) |
| Windows CTest | CTest success | PASS (run #19) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #19) |
| Tray lifecycle | --tray starts and --quit exits | PASS (run #19) |
| Installer compilation | Suborno-Setup-x64.exe generated | PASS (run #19) |
| Silent installation and file deployment | Required binaries and assets exist | PASS (run #19) |
| COM registration | CLSID, exact InProcServer32 path and all five 0x0409 profiles | PASS (run #19) |
| Silent uninstall | COM server and all five profiles removed | PASS (run #19) |
| Interactive typing | Notepad, Word, browser and VS Code across all layouts | BLOCKED: requires an interactive Windows desktop |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | BLOCKED: requires an interactive Windows desktop |
| Upgrade/rollback matrix | Upgrade over a previous release and forced registration-failure rollback | Pending dedicated Windows tests |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

A hosted-runner process smoke test does not prove correct keyboard input in real editor applications. Production sign-off requires interactive typing, accessibility, DPI, upgrade and rollback evidence in addition to CI.
