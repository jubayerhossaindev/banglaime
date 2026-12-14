# Testing & Verification

Suborno IME uses three separate verification levels: portable C++23 engine tests, Windows x64 native build/integration tests, and interactive desktop acceptance. A successful compile alone is not evidence that typing works in a real TSF text store.

## Current verification target: version 1.0.8

The 1.0.8 registration model uses only the user's existing English (United States) language:

- All five Suborno TSF profiles are registered under English (United States), LANGID 0x0409.
- The profiles map to Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- No other TSF language ID is used by the current registration, enablement, or unregistration paths.
- Suborno does not install a Bengali language pack or add a separate Bengali Windows language.
- The built-in US keyboard table is used for physical-key translation.
- Suborno does not publish its own TSF taskbar language-bar item. Windows' system input-language indicator remains OS-managed.
- Installer deploys Noto Sans Bengali as an application font asset; a font is not a Windows language pack.
- The Rich Edit smoke test activates each of the five TSF profiles under LANGID 0x0409 and verifies real Bengali output.

## Automated evidence

GitHub Actions run [#49259466926](https://github.com/jubayerhossaindev/banglaime/actions/runs/49259466926) passed all Linux and Windows jobs for commit `c5ef3d9`.

- Earlier run [#49258317788](https://github.com/jubayerhossaindev/banglaime/actions/runs/49258317788) exposed missing spaces in Avro desktop typing. Version 1.0.8 now commits and inserts spaces in the TSF edit session.
- The successful run verified exact Avro output `আমার সোনার বাংলা` in Notepad, Chrome, Edge, VS Code, and Windows Terminal, including physical Top Bar selection and profile retention across app switches.
- It verified all five layouts in the Rich Edit TSF smoke test and WordPad E2E, plus clean install, 0x0409 profile registration, installer build, and uninstall/data preservation.
- Microsoft Word Desktop is not installed on the hosted runner, so Word-specific acceptance remains unverified.

## Current release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ -std=c++23 -Werror suite | Passed, run #49259466926 |
| Windows x64 strict build and CTest | MSVC C++23 /W4 /WX, native tests, COM exports, tray lifecycle | Passed, run #49259466926 |
| Installer and English-US prerequisites | Warning-free installer build and prerequisite checks | Passed, run #49259466926 |
| Profile registration and typing | Five layouts under English (US) 0x0409 | Passed, run #49259466926 |
| Desktop-app typing | Physical Top Bar selection and real typing in Notepad, Chrome, Edge, VS Code and Windows Terminal; Avro spaces preserved | Passed, run #49259466926 |
| WordPad typing | All five layouts via TSF in hosted Windows Server 2022 | Passed, run #49259466926 |
| Fresh install/uninstall E2E | 0x0409 profile cleanup and user-data preservation | Passed, run #49259466926 |
| Upgrade E2E | Upgrade a previously released installer in place | Not run in this workflow |
| Microsoft Word Desktop | Real typing in installed Word | Unverified; Word is not installed on the hosted runner |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The supplied screenshot shows Windows' `ENG` taskbar input indicator and Bengali entries in the open Windows language flyout. The system indicator is managed by Windows, not the removed Suborno TSF item; the Bengali flyout entries also differ from the English-only `0x0409` CI runner. Hosted-runner tests do not replace acceptance in every editor, mixed-DPI setup, or accessibility workflow.
