# Testing & Verification

Suborno IME uses three separate verification levels: portable C++23 engine tests, Windows x64 native build/integration tests, and interactive desktop acceptance. A successful compile alone is not evidence that typing works in a real TSF text store.

## Current verification target: version 1.0.8

The 1.0.8 registration model uses only the user's existing English (United States) language:

- All five Suborno TSF profiles are registered under English (United States), LANGID 0x0409.
- The profiles map to Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- No other TSF language ID is used by the current registration, enablement, or unregistration paths.
- Suborno does not install a Bengali language pack or add a separate Bengali Windows language.
- The built-in US keyboard table is used for physical-key translation.
- Installer deploys Noto Sans Bengali as an application font asset; a font is not a Windows language pack.
- The Rich Edit smoke test activates each of the five TSF profiles under LANGID 0x0409 and verifies real Bengali output.

## Previous automated evidence

GitHub Actions run [#49258317788](https://github.com/jubayerhossaindev/banglaime/actions/runs/49258317788) found a real Avro spacing regression in desktop E2E: spaces between committed words were missing. The TSF commit path was fixed in 1.0.8; a complete rerun is required to verify the fix.

## Current release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ -std=c++23 -Werror suite | Pending 1.0.8 rerun |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke test | Pending 1.0.8 rerun |
| Windows CTest | All configured native tests pass | Pending 1.0.8 rerun |
| COM DLL exports | Four required exports verified by dumpbin | Pending 1.0.8 rerun |
| Tray lifecycle | --tray starts and --quit exits | Pending 1.0.8 rerun |
| Installer compilation | Suborno-Setup-x64.exe builds without warnings | Pending 1.0.8 rerun |
| Profile registration | Five GUIDs exist under English (US) 0x0409 | Pending 1.0.8 rerun |
| TSF typing smoke test | Each of five layouts types Bengali text under English (US) 0x0409 | Pending 1.0.8 rerun |
| Desktop-app typing | Top Bar selection and real key input in Notepad, Chrome, Edge, VS Code and Terminal, including Avro word spaces | Pending 1.0.8 rerun |
| Uninstall E2E | English (US) TSF profile registrations are removed; per-user data is preserved | Pending 1.0.8 rerun |
| Interactive editor acceptance | Notepad, Word, browsers and VS Code across all five layouts | Pending desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

Hosted-runner Rich Edit tests validate the TSF text-store path. They do not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow.
