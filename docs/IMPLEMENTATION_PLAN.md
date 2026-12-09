# Implementation Plan — Suborno IME

This plan separates source implementation from successful platform verification.

| Phase | Scope | Source status | Verification status |
|---|---|---|---|
| 1–4 | Workspace, BornoTSF audit, GPL attribution and architecture | Implemented | PASS (documented audit) |
| 5–8 | Portable C++23 engine, Unicode, phonetic layouts, Khipro and dictionaries | Implemented | PASS: Linux CI 23/23 |
| 9–11 | Windows TSF/COM DLL and native Win32 host | Implemented | PASS: MSVC x64 build, CTest, COM exports and tray lifecycle (run #16) |
| 12 | Inno Setup x64 packaging and build scripts | Implemented | PASS: installer build, silent install and uninstall (run #16) |
| 13 | Automated unit, regression and golden-corpus tests | Implemented | PASS: Linux 23/23 and Windows CTest (run #16) |
| 14–18 | Five-profile registration, COM cleanup, interactive typing, mixed-DPI, UI Automation, upgrade and rollback | Automation authored | Expanded five-profile CI pending; interactive desktop checks remain BLOCKED until run on a Windows desktop |

## Release acceptance

A release is not Production Ready until:
1. Windows x64 Release builds cleanly with warnings treated as errors.
2. Linux and Windows C++23 test suites pass.
3. COM exports and all five TSF profiles are verified; COM and profile registrations are removed cleanly.
4. The Inno Setup installer builds, installs, upgrades and uninstalls cleanly.
5. Interactive typing is verified in supported real applications and Windows UI accessibility/DPI tests are recorded.
6. Release artifacts include reproducible SHA-256 checksums and GPL/third-party notices.

Do not mark a phase PASS solely because source files or automation scripts exist.
