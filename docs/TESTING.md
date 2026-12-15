# Testing & Verification

Suborno IME uses three verification levels: portable C++23 engine tests, native Windows x64 build/COM/TSF/installer tests, and interactive desktop acceptance. A successful compile is not evidence that typing works in a real TSF text store.

## Current verification target: 1.0.8

- Newly registered TSF profiles use the existing English (United States) language only (0x0409).
- All five Suborno layouts remain independently selectable: Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- The installer does not add Bengali (Bangladesh), install a Bengali language pack, or change the Windows display language.
- The previous five Suborno profile GUIDs under 0x0845 are removed during upgrade/uninstall; no new Suborno profiles are registered under 0x0845.
- The native Restart Manager helper registers Suborno.exe and all versioned SubornoTSF*.dll resources. Silent cleanup never shuts down applications and fails with ERROR_BUSY when a target resource is held.
- The installer verifies TSF/COM cleanup and immediately deletes the versioned TSF DLL. Reboot-deferred deletion is not accepted.
- Elevated machine-wide uninstall preserves HKCU settings and %APPDATA% custom dictionaries.

## Verified CI evidence

| Verification | Evidence | Status |
|---|---|---|
| Linux C++23 engine build, CTest and direct g++ -Werror | Run #49495458167 | PASS |
| Windows x64 C++23 build and CTest | Run #49495458167 | PASS |
| COM exports, TSF registration/unregistration retry, tray lifecycle and warning-free Inno Setup build | Run #49495458167 | PASS |
| Real mapped-DLL lock; silent cleanup refusal without side effects | Run #49495458167 | PASS |
| Immediate uninstall, same-directory reinstall and second uninstall | Run #49495458167 | PASS |
| Genuine 1.0.7 to 1.0.8 in-place upgrade | Run #49495458167 | PASS |
| Legacy 0x0845 profile cleanup and current 0x0409 registration after upgrade | Run #49495458167 | PASS |
| Upgrade settings/AppData preservation and no reboot-deferred file replacement | Run #49495458167 | PASS |
| WordPad real-keyboard typing with all five layouts | Run #49495458167 | PASS |
| Fresh-install typing in Notepad, Chrome, Edge, VS Code and Windows Terminal | Run #49495458167 | PASS |
| Physical Top Bar click-to-type in all five desktop apps | Run #49495458167 | PASS |
| Fresh-install silent uninstall after desktop-app E2E, including final cleanup/data-preservation assertions | Run #49495458167 | CANCELLED by hosted runner shutdown; rerun required |

The dedicated mapped-DLL lifecycle and in-place upgrade jobs passed, but the separate fresh desktop-app job was cancelled during its final uninstall step after typing had passed. Do not treat that cancelled step as an uninstall PASS.

## Borno Phonetic parity

The source-key comparison against upstream BornoTSF commit 2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5 found 38 missing conjunct mappings in the original Suborno implementation. Those were restored and a 193-entry table-driven key/output regression test was added. PR #12 was merged to main and its Linux/Windows desktop E2E run #49493637188 passed.

Overall BornoTSF 1:1 parity is not yet certified. Avro differential testing against a pinned upstream reference is in PR #13; Khipro/National/Probhat differential and edge-case verification remain separate parity gates.

## Release gates still open

| Gate | Required evidence | Status |
|---|---|---|
| Fresh-install uninstall E2E after all five desktop apps and physical Top Bar typing | Complete uninstall, COM/profile/file removal, settings/AppData preservation; rerun without terminating the Actions runner | BLOCKED / rerun required |
| Khipro, National and Probhat full differential corpus | Upstream-vs-current output comparisons and regression tests | NOT COMPLETE |
| Avro differential corpus | Pinned upstream comparison passes on Linux and Windows, with only explicitly documented upstream defects excluded | IN PROGRESS |
| Overall BornoTSF feature/functional parity | Feature-by-feature acceptance and all supported behavior verified | NOT CERTIFIED |
| Windows 10 and Windows 11 interactive acceptance, mixed-DPI and UI Automation | Native user-machine testing beyond hosted runners | NOT VERIFIED |
| Authenticode signing | Trusted publisher certificate and timestamp | NOT CONFIGURED |
| Official GitHub Release | All release gates complete, final hashes and release assets published | NOT PUBLISHED |

A hosted-runner Rich Edit test validates the TSF text-store path, but does not replace interactive acceptance on real Windows 10/11 user machines.
