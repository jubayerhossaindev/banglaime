# Suborno IME Architecture

## 1. Design Philosophy

Suborno IME separates **pure Bangla Unicode text processing** from **Windows TSF/COM/Win32 OS integration**:

```text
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
|                  SubornoIME.dll (x64 COM InProcServer)            |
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
|  - Dictionary (Thread-Safe autocorrect.sbd + User Custom Dictionary)      |
+-------------------------------------------------------------------+
```

## 2. Key Architectural Features

1. **Zero External Third-Party Dependencies**: Replaced `boost::wregex` in `National` and `Probhat` with a fast deterministic C++23 Unicode longest-match & Bengali kar/reph/phala reordering engine (`FixedLayouts.cpp`).
2. **Testable Portable Core (`engine/`)**: All Bangla phonetic transliteration, fixed layout mapping, Khipro MIM state machine, Unicode grapheme cluster handling, dictionary lookup, and composition state transitions compile cleanly with both MSVC (`/std:c++23`) and GCC (`g++ -std=c++23`) without Windows headers.
3. **Standalone Win32 Host (`Suborno.exe`)**: Provides dedicated system tray control, layout switcher, settings editor, keymap reference, and license/about information, communicating live changes to `SubornoIME.dll` via `HKCU\Software\Suborno` and `RegisterWindowMessageW(L"SubornoIME_SettingsChanged")`.
4. **Safe `Ctrl+Alt+B` Layout/IME Switching**: Implemented both as a TSF preserved key / key-event shortcut inside `SubornoIME.dll` (committing any active composition cleanly before toggling/cycling) and monitored with conflict-safe state updates.
5. **Clean Deployment**: Installed into `%ProgramFiles%\Suborno` (`{autopf64}\Suborno`)—never copied to `System32` or `SysWOW64`.
6. **Per-Monitor DPI & Multi-Monitor Candidate UI**: `CandidateWindow` uses `GetDpiForWindow`, `MonitorFromRect(..., MONITOR_DEFAULTTONEAREST)`, and `rcWork` clamping to avoid clipping across mixed-DPI multi-monitor setups.

## 3. TSF Registration Model

- **CLSID (`SubornoTSFCLSID`)**: `{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}`
- **Language ID**: `TEXTSERVICE_LANGID` resolves to Bangla (Bangladesh), `0x0845`. The single Suborno TSF profile is registered only under this existing Windows language.
- **Keyboard mapping**: The built-in English (US) keyboard HKL is used for physical-key translation. It does not install or register any additional Windows language.
- **Registration scope**: Registration, profile-state inspection, and unregistration operate only on the single Suborno profile under `0x0845`, plus removal of the legacy per-layout GUIDs below; no cross-language migration is performed.
- **Profile GUID** (one profile for all layouts): `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`
- **Legacy profile GUIDs**: `...E502` (Avro), `...E503` (Khipro), `...E504` (National), and `...E505` (Probhat) were per-layout profiles in older versions. They are never registered now; upgrade and uninstall clean them up.
- **Layout selection**: The active layout is not a TSF profile choice: it is the `CurrentLayout` DWORD under `HKCU\Software\Suborno`, selected from the Top Bar or tray menu. `LayoutId` values: Borno Phonetic `1`, Khipro `2`, Avro Phonetic `3`, National (Jatiyo) `5`, Probhat `6`. `Win + Space` therefore cycles input methods, not Suborno layouts; there is one Suborno entry.
- **Language bar indicator**: Hiding the Windows language bar / input indicator is **optional and off by default**: install leaves it unchanged. Only the Settings opt-in applies the legacy bar ON with `ShowStatus=3` (Hidden) under `HKCU\Software\Microsoft\CTF\LangBar`, saving the previous values once and restoring them on untick/uninstall. Whether the taskbar indicator itself disappears is an undocumented side effect, not a guarantee (real-PC visual proof required); Settings also offers the Windows Taskbar settings button (`ms-settings:taskbar`) for the safest Input Indicator off switch, and warns in easy Bangla that the opt-in affects all languages.
- **Per-app input**: If Windows per-app input ("Let me use a different input method for each app window") is enabled, a newly focused app would otherwise start on the default input method; when Bangla mode is on, Suborno activates its single profile in the app that comes to the foreground, with the layout taken from the registry, so Bangla typing follows the user without re-selecting a layout per app.
- **User Settings Registry Key**: `HKEY_CURRENT_USER\Software\Suborno`
