# Implementation Plan — Suborno IME

This plan separates source implementation from successful platform verification.

| Phase | Scope | Source status | Verification status |
|---|---|---|---|
| 1–4 | Workspace, upstream-source audit, GPL attribution and architecture | Implemented | PASS (documented audit) |
| 5–8 | Portable C++23 engine, Unicode, phonetic layouts, Khipro and dictionaries | Implemented | PASS: Linux CI 23/23 |
| 9–11 | Windows TSF/COM DLL and native Win32 host | Implemented | PASS: MSVC x64 build, CTest, COM exports and tray lifecycle (run #19) |
| 12 | Inno Setup x64 packaging and build scripts | Implemented | PASS: installer build, silent install and uninstall (run #19) |
| 13 | Automated unit, regression and golden-corpus tests | Implemented | PASS: Linux 23/23 and Windows CTest (run #19) |
| 14–18 | English-profile registration, interactive typing, mixed-DPI, UI Automation, upgrade and rollback | CI automation authored | PASS (historical, five-profile era): all five English (US) profiles registered and removed cleanly (run #19); single-profile registration supersedes this and needs its own CI evidence; interactive desktop checks remain BLOCKED until run on a Windows desktop |

## Language integration

Suborno registers its single TSF language profile (`...E501`) under English (United States), LANGID 0x0409; layouts are selected via the `CurrentLayout` registry value. This lets users select Suborno from their existing English input language without installing a separate Bengali Windows language pack. The Windows display language is not changed.

## Release acceptance

A release is not fully Production Ready until:
1. Windows x64 Release builds cleanly with warnings treated as errors.
2. Linux and Windows C++23 test suites pass.
3. COM exports, the single English (US) TSF profile (`...E501`, legacy GUIDs absent), and clean registration removal are verified.
4. The Inno Setup installer builds and passes install/uninstall and upgrade tests.
5. Interactive typing is verified in supported real applications and Windows UI accessibility/DPI tests are recorded.
6. Release artifacts include reproducible SHA-256 checksums and GPL/third-party notices.
7. The release is signed with a trusted Authenticode certificate where a publisher certificate is available.

Do not mark a phase PASS solely because source files or automation scripts exist.
