# Testing & Verification

Suborno IME uses three separate verification levels: portable C++23 engine tests, Windows x64 native build/integration tests, and interactive desktop acceptance. A source change or successful compile is not evidence that typing works in a real TSF text store.

## Current verification target: version 1.0.5

The current branch changes the TSF registration model to match BornoTSF:

- Five profiles are registered under Bengali (Bangladesh), LANGID 0x0845.
- The five profiles map individually to Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- The built-in US keyboard HKL is used only for physical-key translation; no Suborno profile is registered under English (United States), 0x0409.
- Upgrade removes the five previous English-US profile registrations.
- Installer deploys Noto Sans Bengali and its OFL license. The Windows Rich Edit smoke test verifies that GDI can enumerate the installed font before checking typing.
- The Rich Edit smoke test activates each of the five TSF profile GUIDs separately, verifies the active profile, and checks real Bengali output.

## Historical evidence

GitHub Actions run #45 tested an earlier 1.0.4 implementation:

- Linux C++23 engine tests and Windows x64 MSVC build passed.
- Tray lifecycle, COM exports, installer compilation, and Rich Edit typing smoke tests passed for the older one-profile/English-US registration design.
- This evidence is historical only. It does not verify the current 1.0.5 five-profile Bengali registration or the new font-install path.

## Current release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ -std=c++23 -Werror suite | Pending current commit |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke test | Pending current commit |
| Windows CTest | All configured native tests pass | Pending current commit |
| COM DLL exports | Four required exports verified by dumpbin | Pending current commit |
| Tray lifecycle | --tray starts and --quit exits | Pending current commit |
| Installer compilation | Suborno-Setup-x64.exe builds without warnings | Pending current commit |
| Profile registration | Five GUIDs exist under Bengali 0x0845; none remain under English-US 0x0409 | Pending current commit |
| TSF typing smoke test | Each of five profiles types Bengali text in Rich Edit 4.1 | Pending current commit |
| Bengali font install | Noto Sans Bengali installed and enumerated by GDI | Pending current commit |
| Upgrade E2E | Genuine 1.0.2 install upgrades to 1.0.5; profiles migrate to 0x0845 | Pending current commit |
| Uninstall E2E | Both language-ID profile sets and COM server are removed; per-user data is preserved | Pending current commit |
| Interactive editor acceptance | Notepad, Word, browsers and VS Code across all five layouts | Pending desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The hosted-runner Rich Edit test validates the TSF text-store path for its five test cases. It does not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow.
