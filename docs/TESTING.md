# Testing & Verification

Suborno IME uses three separate verification levels: portable C++23 engine tests, Windows x64 native build/integration tests, and interactive desktop acceptance. A successful compile alone is not evidence that typing works in a real TSF text store.

## Current verification target: version 1.0.6

The 1.0.6 registration model keeps Windows Language Settings on the user's existing English (United States) language:

- All five Suborno TSF profiles are registered under English (United States), LANGID 0x0409.
- The profiles map to Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- The previous Bengali (Bangladesh), LANGID 0x0845, Suborno profile registrations are removed during successful registration and uninstall.
- Suborno does not install a Bengali language pack or add Bengali (Bangladesh) as a separate Windows language.
- The built-in US keyboard table is used for physical-key translation.
- Installer deploys Noto Sans Bengali as an application font asset; a font is not a Windows language pack.
- The Rich Edit smoke test activates each of the five TSF profiles under LANGID 0x0409 and verifies real Bengali output.

## Previous automated evidence

GitHub Actions run #48871002446 passed for the earlier 1.0.5 source. That run validated the five-profile Bengali (Bangladesh) registration model and is historical only; it does not verify the corrected 1.0.6 English (US)-only registration model.

## Current release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ -std=c++23 -Werror suite | Pending 1.0.6 workflow |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke test | Pending 1.0.6 workflow |
| Windows CTest | All configured native tests pass | Pending 1.0.6 workflow |
| COM DLL exports | Four required exports verified by dumpbin | Pending 1.0.6 workflow |
| Tray lifecycle | --tray starts and --quit exits | Pending 1.0.6 workflow |
| Installer compilation | Suborno-Setup-x64.exe builds without warnings | Pending 1.0.6 workflow |
| Profile registration | Five GUIDs exist under English (US) 0x0409; none remain under Bengali 0x0845 | Pending 1.0.6 workflow |
| TSF typing smoke test | Each of five layouts types Bengali text under English (US) 0x0409 | Pending 1.0.6 workflow |
| Upgrade E2E | Genuine 1.0.2 install upgrades to 1.0.6 without adding Bengali language registration | Pending 1.0.6 workflow |
| Uninstall E2E | English and legacy Bengali profile registrations are removed; per-user data is preserved | Pending 1.0.6 workflow |
| Interactive editor acceptance | Notepad, Word, browsers and VS Code across all five layouts | Pending desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

Hosted-runner Rich Edit tests validate the TSF text-store path. They do not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow.
