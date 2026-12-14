# Implementation Plan — Suborno IME

This plan separates source implementation from successful platform verification.

| Phase | Scope | Source status | Verification status |
|---|---|---|---|
| 1–4 | Workspace, BornoTSF audit, GPL attribution and architecture | Implemented | PASS (documented audit) |
| 5–8 | Portable C++23 engine, Unicode, phonetic layouts, Khipro and dictionaries | Implemented | PASS: Linux CI 23/23 |
| 9–11 | Native Win32 host, app-owned keyboard hook, and legacy TSF cleanup | Implemented | 1.0.9 Windows CI and interactive typing verification pending |
| 12 | Inno Setup x64 packaging and build scripts | Implemented | PASS: installer build, silent install and uninstall (run #19) |
| 13 | Automated unit, regression and golden-corpus tests | Implemented | PASS: Linux 23/23 and Windows CTest (run #19) |
| 14–18 | No-profile install, interactive typing, taskbar screenshots, mixed-DPI, UI Automation, upgrade and rollback | CI automation authored | 1.0.9 Windows CI pending; manual accessibility and elevated-app acceptance remain |

## Language integration

The installer requires English (United States) and the standard US keyboard in the current user's language list for physical-key translation. Suborno does not register Windows language profiles or change the Windows display language. Its running app host provides the global input hook.

## Release acceptance

A release is not fully Production Ready until:
1. Windows x64 Release builds cleanly with warnings treated as errors.
2. Linux and Windows C++23 test suites pass.
3. The app-owned hook builds and types correctly; clean absence of TSF COM/profile registration is verified.
4. The Inno Setup installer builds and passes install/uninstall and upgrade tests.
5. Interactive typing is verified in supported real applications and Windows UI accessibility/DPI tests are recorded.
6. Release artifacts include reproducible SHA-256 checksums and GPL/third-party notices.
7. The release is signed with a trusted Authenticode certificate where a publisher certificate is available.

Do not mark a phase PASS solely because source files or automation scripts exist.
