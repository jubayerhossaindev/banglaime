# Suborno IME Architecture

## 1. Design Philosophy

Suborno separates the **portable Bangla Unicode engine** from the **native Win32 application shell**. The Windows build intentionally does not publish a TSF keyboard profile to the operating system:

```
+-------------------------------------------------------------------+
|                     Suborno.exe (Win32 App)                       |
|  - Single-Instance Guard (Mutex)                                  |
|  - System Tray Icon & Layout Quick-Switch Menu                    |
|  - Main Control Window, Settings Dialog, Keymap & About/License   |
|  - Active Layout & Shortcut (Ctrl+Alt+B) Coordinator              |
+------------------------------+------------------------------------+
                               | Registry (HKCU\Software\Suborno)
                               | + Registered Window Broadcast (WM_SUBORNO_SETTINGS_CHANGED)
+------------------------------v------------------------------------+
|                  SubornoTSF.dll (x64 COM InProcServer)            |
|  - ITfTextInputProcessorEx, ITfKeyEventSink, ITfCompositionSink   |
|  - ITfThreadMgrEventSink, ITfTextEditSink, ITfThreadFocusSink     |
|  - ITfDisplayAttributeProvider, ITfLangBarItemButton              |
|  - Per-Monitor v2 DPI-Aware CandidateWindow                       |
|  - Ctrl+Alt+B Preserved Key + Safe Composition Commit on Switch   |
+------------------------------+------------------------------------+
                               | Direct C++23 Calls (UTF-8 / UTF-16)
+------------------------------v------------------------------------+
|             suborno_engine (Portable C++23 Core Library)          |
|  - Unicode (UTF-8/16/32, Grapheme Clusters, Bengali Classifiers)  |
|  - ImeEngine (Composition, Backspace, Candidates, Layout Switch)  |
|  - BornoPhonetic, AvroPhonetic, KhiproEngine, FixedLayouts        |
|  - Dictionary (Thread-Safe ac.json + User Custom Dictionary)      |
+-------------------------------------------------------------------+
```

## 2. Key Architectural Improvements Over BornoTSF

1. **Zero External Third-Party Dependencies**: Replaced `boost::wregex` in `National` and `Probhat` with a fast deterministic C++23 Unicode longest-match & Bengali kar/reph/phala reordering engine (`FixedLayouts.cpp`).
2. **Testable Portable Core (`src/engine/`)**: All Bangla phonetic transliteration, fixed layout mapping, Khipro MIM state machine, Unicode grapheme cluster handling, dictionary lookup, and composition state transitions compile cleanly with both MSVC (`/std:c++23`) and GCC (`g++ -std=c++23`) without Windows headers.
3. **Standalone Win32 Host (`Suborno.exe`)**: Provides the system tray, settings editor, keymap reference, and license/about information. Settings are stored under `HKCU\Software\Suborno`.
4. **English-only Windows input list**: The Windows build does not register `GUID_TFCAT_TIP_KEYBOARD`, does not publish a TSF language profile, and does not auto-activate a Suborno profile. The portable C++23 layouts remain available to engine tests only.
5. **Clean Deployment**: Installed into `%ProgramFiles%\Suborno` (`{autopf64}\Suborno`)—never copied to `System32` or `SysWOW64`.
6. **Per-Monitor DPI & Multi-Monitor Candidate UI**: `CandidateWindow` uses `GetDpiForWindow`, `MonitorFromRect(..., MONITOR_DEFAULTTONEAREST)`, and `rcWork` clamping to avoid clipping across mixed-DPI multi-monitor setups.

## 3. Windows Input Registration Model

- The Windows build keeps the system input list unchanged. It does not register a TSF language profile and does not register `GUID_TFCAT_TIP_KEYBOARD`.
- The COM CLSID `{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}` is retained only for compatibility and cleanup of profiles created by older builds.
- `RemoveAllWindowsInputProfiles()` uses `ITfInputProcessorProfileMgr::UnregisterProfile(..., TF_URP_ALLPROFILES)` so upgrades remove every Suborno profile created by earlier versions.
- Registration also removes the old Suborno keyboard category. Startup does not call `ActivateProfile` or enable a Suborno language profile.
- Borno, Avro, Khipro, National and Probhat remain portable C++23 engine layouts. They are not Windows input methods in this configuration.

## 4. User Settings

- User settings remain under `HKEY_CURRENT_USER\Software\Suborno`.
- The machine-wide installer does not directly read, write, or delete per-user settings.
