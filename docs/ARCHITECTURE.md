# Suborno IME Architecture

## 1. Design Philosophy

Suborno IME separates **pure Bangla Unicode text processing** from **Windows TSF/COM/Win32 OS integration**:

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
|  - ITfDisplayAttributeProvider                                    |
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
3. **Standalone Win32 Host (`Suborno.exe`)**: Provides dedicated system tray control, layout switcher, settings editor, keymap reference, and license/about information, communicating live changes to `SubornoTSF.dll` via `HKCU\Software\Suborno` and `RegisterWindowMessageW(L"SubornoIME_SettingsChanged")`.
4. **Safe `Ctrl+Alt+B` Layout/IME Switching**: Implemented both as a TSF preserved key / key-event shortcut inside `SubornoTSF.dll` (committing any active composition cleanly before toggling/cycling) and monitored with conflict-safe state updates.
5. **Clean Deployment**: Installed into `%ProgramFiles%\Suborno` (`{autopf64}\Suborno`)—never copied to `System32` or `SysWOW64`.
6. **Per-Monitor DPI & Multi-Monitor Candidate UI**: `CandidateWindow` uses `GetDpiForWindow`, `MonitorFromRect(..., MONITOR_DEFAULTTONEAREST)`, and `rcWork` clamping to avoid clipping across mixed-DPI multi-monitor setups.

## 3. TSF Registration Model

- **CLSID (`SubornoTSFCLSID`)**: `{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}`
- **Language ID**: `TEXTSERVICE_LANGID` resolves to English (United States), `0x0409`. All five Suborno TSF profiles are registered only under this existing Windows language.
- **Keyboard mapping**: The built-in English (US) keyboard HKL is used for physical-key translation. It does not install or register any additional Windows language.
- **Taskbar indicator**: The TSF does not publish a language-bar button in the taskbar and removes that capability when upgrading older installs. The separate Suborno system-tray app remains available; Windows' standard indicator for the active English (US) profile is still OS-managed.
- **Registration scope**: Registration, profile-state inspection, and unregistration operate only on the five Suborno profiles under `0x0409`; no cross-language migration or legacy-language cleanup is performed.
- **Profile GUIDs** (five independent TSF profiles, same model as BornoTSF):
  - Borno Phonetic: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`
  - Avro Phonetic: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}`
  - Khipro: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}`
  - National (Jatiyo): `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}`
  - Probhat: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}`
- **User Settings Registry Key**: `HKEY_CURRENT_USER\Software\Suborno`
