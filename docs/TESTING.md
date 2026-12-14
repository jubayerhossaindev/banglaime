# Testing & Verification

Suborno 1.0.9 processes keystrokes through a global low-level hook owned by its running desktop host. Layout selection does not register a TSF text service, Windows language profile, or Suborno taskbar language-bar item. It uses Windows APIs and the built-in US keyboard translation; no Bengali Windows language pack, third-party runtime, browser extension, or driver is required. The Suborno tray host must be running for the hook to work.

## Verification gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, and direct `g++ -std=c++23 -Werror` suite | Pending 1.0.9 CI |
| Windows x64 build and CTest | MSVC `/W4 /WX`, native tests, COM export checks, tray lifecycle | Pending 1.0.9 CI |
| Installer and prerequisites | Warning-free installer build; English (US) prerequisite checks | Pending 1.0.9 CI |
| No TSF registration | Fresh install leaves the TSF COM server and `LanguageProfile` registry keys absent | Pending 1.0.9 CI |
| Desktop typing | Physical Top Bar selection and verified Bengali output in Notepad, Chrome, Edge, VS Code, and Windows Terminal | Pending 1.0.9 CI |
| WordPad typing | Physical Top Bar selection and verified Bengali output for Borno and Avro | Pending 1.0.9 CI |
| Taskbar appearance | Five full-desktop screenshots from interactive CI, including the taskbar, for visual inspection | Pending 1.0.9 CI |
| Uninstall | No TSF registration remains; user settings and data are preserved | Pending 1.0.9 CI |
| Microsoft Word Desktop | Real typing in installed Word | Not covered by the hosted runner |
| Elevated apps, secure desktop, mixed-DPI and accessibility | Manual acceptance on supported Windows configurations | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The CI screenshot artifact is needed to determine whether the runner displays an `ENG` indicator. Suborno does not create Windows input-language profiles, but the visibility of Windows' own input indicator is controlled by Windows settings and any other installed input methods; Suborno cannot guarantee that an indicator configured by the operating system will be hidden.
