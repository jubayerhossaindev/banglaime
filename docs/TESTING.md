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

## Latest automated acceptance evidence

GitHub Actions run #48870495643 completed successfully for the current 1.0.5 source:

- Linux C++23 engine build, CTest and direct compiler verification passed.
- Windows x64 MSVC C++23 build and CTest passed with strict warnings.
- Native TSF DLL exports, tray host lifecycle, and warning-free Inno Setup compilation passed.
- Installer registered all five profile GUIDs under Bengali (Bangladesh), LANGID 0x0845, and removed the old English-US (0x0409) profiles during the 1.0.2 -> 1.0.5 upgrade.
- The installed Noto Sans Bengali font was found by GDI.
- Rich Edit 4.1 typed Bengali text successfully through each of the five BornoTSF-style TSF profiles: Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- Silent uninstall removed COM registration and all five profile GUIDs from both language IDs, preserved HKCU/AppData sentinels, and removed installed application binaries.
- Setup SHA-256: C2EED3644F56765F1ABB9B9D9BCECD0FA51E9AADC31E9999B6B683383CBF79DE.

The earlier GitHub Actions run #45 tested a previous 1.0.4 one-profile/English-US design and is not used as evidence for the current implementation.

## Current release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ -std=c++23 -Werror suite | PASS (run #48870495643) |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke test | PASS (run #48870495643) |
| Windows CTest | All configured native tests pass | PASS (run #48870495643) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #48870495643) |
| Tray lifecycle | --tray starts and --quit exits | PASS (run #48870495643) |
| Installer compilation | Suborno-Setup-x64.exe builds without warnings | PASS (run #48870495643) |
| Profile registration | Five GUIDs exist under Bengali 0x0845; none remain under English-US 0x0409 | PASS (run #48870495643) |
| TSF typing smoke test | Each of five profiles types Bengali text in Rich Edit 4.1 | PASS (run #48870495643) |
| Bengali font install | Noto Sans Bengali installed and enumerated by GDI | PASS (run #48870495643) |
| Upgrade E2E | Genuine 1.0.2 install upgrades to 1.0.5; profiles migrate to 0x0845 | PASS (run #48870495643) |
| Uninstall E2E | Both language-ID profile sets and COM server are removed; per-user data is preserved | PASS (run #48870495643) |
| Interactive editor acceptance | Notepad, Word, browsers and VS Code across all five layouts | Pending desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The hosted-runner Rich Edit test validates the TSF text-store path for its five test cases. It does not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow.
