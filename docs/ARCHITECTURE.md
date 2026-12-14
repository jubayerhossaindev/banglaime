# Suborno IME Architecture

## 1. Design Philosophy

Suborno IME separates **pure Bangla Unicode text processing** from its **Win32 desktop host**. Current typing is handled by the running application's low-level keyboard hook; the TSF DLL is retained only for removing registrations made by older releases.

```
+-------------------------------------------------------------------+
|                     Suborno.exe (Win32 App)                       |
|  - Single-Instance Guard, System Tray and Top Bar                  |
|  - Settings, keymap, about/license and layout selection             |
|  - Global low-level keyboard hook while the host is running         |
+------------------------------+------------------------------------+
                               | Registry (HKCU\Software\Suborno)
                               | Registered Window Broadcast
+------------------------------v------------------------------------+
| KeyboardHook -> ImeEngine -> SendInput(KEYEVENTF_UNICODE)           |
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
3. **Standalone Win32 Host (`Suborno.exe`)**: Provides the system tray, Top Bar layout switcher, settings editor, keymap reference, and license/about information. Settings changes update the local hook and are broadcast to app windows.
4. **Desktop-wide input**: The host translates physical US-layout keystrokes with the C++23 engine and replaces active composition with Unicode input. It requires the host to remain running and does not guarantee input in elevated or secure-desktop applications.
5. **Clean Deployment**: Installed into `%ProgramFiles%\Suborno` (`{autopf64}\Suborno`)—never copied to `System32` or `SysWOW64`. The installer does not register the legacy TSF DLL.

## 3. Legacy TSF Cleanup

- **CLSID (`SubornoTSFCLSID`)**: `{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}`; retained for cleanup of previous releases.
- **Registration state**: The current installer does not register the DLL and verifies the legacy `LanguageProfile` tree and COM InProcServer32 key are absent.
- **Legacy profile GUIDs** (used by the older TSF implementation):
  - Borno Phonetic: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`
  - Avro Phonetic: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}`
  - Khipro: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}`
  - National (Jatiyo): `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}`
  - Probhat: `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}`
- **User Settings Registry Key**: `HKEY_CURRENT_USER\Software\Suborno`
