# Testing & Verification

Suborno IME uses three separate verification levels: portable C++23 engine tests, Windows x64 native build/integration tests, and interactive desktop acceptance. A successful compile alone is not evidence that typing works in a real TSF text store.

## Current verification target: version 1.0.7

The 1.0.7 registration model uses only the user's existing English (United States) language:

- All five Suborno TSF profiles are registered under English (United States), LANGID 0x0409.
- The profiles map to Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- No other TSF language ID is used by the current registration, enablement, or unregistration paths.
- Suborno does not install a Bengali language pack or add a separate Bengali Windows language.
- The built-in US keyboard table is used for physical-key translation.
- Installer deploys Noto Sans Bengali as an application font asset; a font is not a Windows language pack.
- The Rich Edit smoke test activates each of the five TSF profiles under LANGID 0x0409 and verifies real Bengali output.

## Commit-specific automated evidence

Use the latest GitHub Actions run for the commit being reviewed. A passing run for an earlier commit does not validate subsequent source changes.

## Current release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ -std=c++23 -Werror suite | Verify on reviewed commit |
| Linux ASan/UBSan tests | Debug CMake build with AddressSanitizer and UndefinedBehaviorSanitizer | Verify on reviewed commit |
| Linux coverage | gcovr line coverage report for `engine/src/` | Verify on reviewed commit |
| Portable layout regressions | Khipro port and phonetic layout tests included in root CTest | Verify on reviewed commit |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke test | Verify on reviewed commit |
| Windows CTest | All configured native tests pass | Verify on reviewed commit |
| COM DLL exports | Four required exports verified by dumpbin | Verify on reviewed commit |
| Tray lifecycle | --tray starts and --quit exits | Verify on reviewed commit |
| Installer compilation | Suborno-Setup-x64.exe builds without warnings | Verify on reviewed commit |
| Profile registration | Five GUIDs exist under English (US) 0x0409 | Verify on reviewed commit |
| TSF typing smoke test | Each of five layouts types Bengali text under English (US) 0x0409 | Verify on reviewed commit |
| Upgrade and uninstall E2E | Install/upgrade/uninstall preserve user data and clean TSF registrations | Verify on reviewed commit |
| Interactive editor acceptance | Notepad, Word, browsers and VS Code across all five layouts | Pending desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

Hosted-runner Rich Edit tests validate the TSF text-store path. They do not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow.
