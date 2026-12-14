# Upstream Repository & Environment Audit — Suborno IME

## 1. Environment & Workspace Audit

| Item | Observed Evidence | Status | Impact & Recommended Action |
|---|---|---|---|
| Workspace root (`/app/applet`) | Fresh AI Studio Vite/React template (`package.json`, `index.html`, `src/App.tsx`); no pre-existing Suborno C++ files or `.git` repository | PASS (audited) | Preserve template shell without adding JS/TS IME logic; build complete native C++23 Suborno IME codebase under `src/`, `assets/`, `tests/`, `installer/windows/`, `docs/`. |
| Operating System | `Linux localhost 4.19.0-gvisor ... x86_64 GNU/Linux` (Debian GNU/Linux 12 bookworm) | BLOCKED (for Windows runtime) | Native Windows 10/11 x64 runtime, MSVC (`cl.exe`), Windows SDK (`msctf.h`, `windows.h`), and `ISCC.exe` are unavailable in this Linux sandbox. |
| C++ Compiler | `g++ (Debian 12.2.0-14+deb12u1) 12.2.0` (`-std=c++20` supported) | PASS (for portable C++23 engine & tests) | Compile and verify all platform-independent C++23 engine, layout parsers, Unicode, dictionary, and golden corpus tests natively using `g++ -std=c++20`. |
| CMake / Ninja / MSVC / ISCC | `cmake`: not installed; `cl.exe`: unavailable; `ISCC.exe`: unavailable; `wine`: unavailable | BLOCKED (Windows build & installer compilation) | Author complete `CMakeLists.txt`, `CMakePresets.json`, Windows `.bat` build scripts, and `installer/windows/suborno_installer.iss` ready for Windows MSVC + ISCC compilation, and clearly mark Windows binary/installer verification as `BLOCKED`. |
| Upstream Source Access | `https://github.com/JayedAhsan/BornoTSF` cloned to `/tmp/BornoTSF` | PASS | Full source audit completed on all upstream files. |

---

## 2. Upstream BornoTSF File-by-File Audit

### 2.1 Build, Licensing & Metadata
- **Path**: `LICENSE.md`, `README.md`, `BornoTSF.vcxproj`, `BornoTSF.slnx`, `BornoTSF.def`, `BornoTSF.rc`
- **Evidence**:
  - Licensed under **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**, Copyright (C) 2026 Jayed Ahsan Saad.
  - `BornoTSF.vcxproj` targets C++17 (`stdcpp17`), links `shlwapi.lib`, and requires external `$(BOOST_ROOT)` solely for `boost/regex/v5/regex.hpp` in `National.cpp` and `Probhat.cpp`.
  - No standalone host executable (`*.exe`); only builds `BornoTSF.dll` (`2026.8.3.0`).
- **Impact**: External Boost dependency complicates reproducible builds and slows per-keystroke processing. Missing `Suborno.exe` standalone host/tray/settings application.
- **Recommended Action**: Adopt `GPL-3.0-or-later`, preserve all upstream notices, migrate to C++23, eliminate Boost via a zero-dependency deterministic C++23 layout rule engine, and implement `Suborno.exe` alongside `SubornoTSF.dll`.

### 2.2 Registration & Deployment Scripts
- **Path**: `Register.cpp`, `DllMain.cpp`, `infra/Server.cpp`, `reg_bornoTSF.bat`, `unreg_bornoTSF.bat`
- **Evidence**:
  - `reg_bornoTSF.bat` copies `BornoTSF.dll` directly into `%windir%\System32` and `%windir%\SysWOW64` and runs `regsvr32 /s`.
  - `Register.cpp` lines 183 and 210 use MSVC-specific `for each(GUID guid in SupportCategories)` instead of standard C++23 range-based `for`.
  - `Register.cpp::RegisterProfiles()` loops over `ProfileItems` and checks `FAILED(hr)` at loop end, but ignores `pProfiles->EnableLanguageProfile(...)` return codes and does not roll back partial profile registrations if an iteration fails.
  - `unreg_bornoTSF.bat` unconditionally deletes `ac.json` and `bn-khipro.mim` from `%APPDATA%` and `%ProgramData%`.
- **Impact**: Copying DLLs to `System32` violates Windows deployment hygiene and least-privilege standards. Partial registration failures can leave orphaned TSF profiles. Uninstaller script removes user-writable `%APPDATA%` data unexpectedly.
- **Recommended Action**: Install `SubornoTSF.dll` and `Suborno.exe` exclusively in `{autopf64}\Suborno` via Inno Setup; replace `for each` with standard C++23 range-for; check every `HRESULT` with automatic rollback; preserve `%APPDATA%\Suborno` user data during upgrade and normal uninstallation.

### 2.3 Core TSF & Composition Pipeline
- **Path**: `core/BornoTSF.h`, `core/BornoTSF.cpp`, `core/Globals.h`, `core/Globals.cpp`, `core/Settings.h`, `core/Define.h`
- **Evidence**:
  - Implements `ITfTextInputProcessorEx`, `ITfThreadMgrEventSink`, `ITfTextEditSink`, `ITfKeyEventSink`, `ITfCompositionSink`, `ITfDisplayAttributeProvider`, `ITfActiveLanguageProfileNotifySink`, `ITfThreadFocusSink`, `ITfFunctionProvider`, `ITfFnGetPreferredTouchKeyboardLayout`.
  - `Global::isImeEnabled`, `Global::currentLayout`, `Global::phoneticCorrection`, `Global::typingStyle`, `Global::enabledLayouts` are non-atomic global mutable variables.
  - `CompositionProcessorEngine.cpp` manages raw `new[]`/`delete[]` `_mappedBuffer` and `BornoTSFArray<CStringRange>`.
  - **Missing `Ctrl+Alt+B` shortcut**: `KeyEventSink.cpp` and `CompositionProcessorEngine.cpp` have no handler or preserved key for `Ctrl+Alt+B` IME/layout switching.
- **Impact**: Manual raw pointer management risks leaks/UB; lack of `Ctrl+Alt+B` fails core Bangla IME usability expectations; global mutable state across COM instances/threads is unsafe.
- **Recommended Action**: Refactor engine state into per-instance RAII C++23 classes with `std::wstring`/`std::vector`, add `Ctrl+Alt+B` switching with safe active-composition commit/flush and conflict detection, and synchronize shared settings via `std::shared_mutex` + Registry/IPC notification.

### 2.4 Keyboard Parsers & Unicode Correctness
- **Path**: `layoutParsers/Transliterators/BornoPhonetic.hpp`, `AvroPhonetic.hpp`, `AutoCorrectMap.hpp`, `Khipro.cpp`, `layoutParsers/khipro-port/mim_engine.cpp`, `layoutParsers/Layouts/National.cpp`, `Probhat.cpp`
- **Evidence**:
  - **Defect 1 (`BornoPhonetic.hpp` lines 25-44)**: `RemoveConsecutiveKarSigns(const std::string& str)` passes UTF-8 `char` bytes (`str[i]`) into `IsKarSign(wchar_t c)` checking `0x09BE..0x09CC`. Because UTF-8 encodes Bengali code points as 3-byte sequences (`0xE0 0xA6/0xA7 ...`), a single `char` is never `>= 0x09BE`. Consecutive kar normalization is completely non-functional in upstream!
  - **Defect 2 (`National.cpp` & `Probhat.cpp`)**:
    - Depend on `boost::wregex` and execute ~80 sequential `regex_replace` passes per keystroke.
    - Traditional mode kar-before-consonant rules only match 1 consonant (`[ক-হড়ঢ়য়]`) or 2-consonant conjuncts (`[ক-হড়ঢ়য়]্[ক-হড়ঢ়য়]`), failing on 3+ consonant clusters (`ক্ষ্ম`, `ন্তু`, `স্ত্র`, `ঙ্ক্ষ`) and missing `c([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])f` (`ো`) / `c([ক-হড়ঢ়য়]্[ক-হড়ঢ়য়])X` (`ৌ`) rules.
    - `Probhat.cpp` line 55/56 contains unknown escape `\/` in string literal.
  - **Defect 3 (`Khipro.cpp` & `DictionaryLoader.cpp`)**: Only search `%APPDATA%\BornoTSF` and `%ProgramData%\BornoTSF`, ignoring the application/DLL install directory (`<AppDir>\layouts\bn-khipro.mim`, `<AppDir>\dictionaries\ac.json`).
  - **Defect 4 (`DictionaryLoader.cpp`)**: `GetMap()` returns an unprotected reference to `_acMap` outside `_cs`; JSON `\uXXXX` parser does not handle UTF-16 surrogate pairs.
  - **Defect 5 (`AvroPhonetic.hpp`)**: Uses legacy stateful fields (`pEnglishText`, `pos`, `ln`, `Rs`) on a single shared engine instance without synchronization.
- **Impact**: Corrupted consecutive kars in Borno Phonetic, broken conjunct + pre-base kar typing in Traditional National/Probhat, missing assets when running portable/installed in Program Files, and thread-safety hazards.
- **Recommended Action**: Fix all 5 root causes in the C++23 `suborno::engine` module and verify with automated unit + golden corpus regression tests.

### 2.5 Native UI & Candidate Window
- **Path**: `display/CandidateWindow.cpp`, `infra/LanguageBar.cpp`, `BornoTSF.rc`
- **Evidence**:
  - `CandidateWindow.cpp::MoveToComposition()` clamps coordinates using `GetSystemMetrics(SM_CXSCREEN)` and `SM_CYSCREEN`, which only reflects the primary monitor and fails on multi-monitor / mixed-DPI setups.
  - Hardcoded `-16` logical font height without `GetDpiForWindow(hwnd)` scaling.
  - `IDR_BORNO_TRAY` menu resource exists in `BornoTSF.rc`, but there is no tray window message loop or host executable.
  - `AboutDlgProc` and `SettingsDlgProc` open external `codepotro.com` URLs and use `BornoTSF` branding.
- **Impact**: Candidate window can clip off secondary monitors or render tiny on 4K/150%+ DPI displays; no standalone tray/UI app (`Suborno.exe`).
- **Recommended Action**: Implement Per-Monitor v2 DPI scaling (`GetDpiForWindow`) and `MonitorFromRect`/`GetMonitorInfoW` work-area clamping in `CandidateWindow`, add UIA-friendly accessibility metadata, and build `Suborno.exe` with native Win32 Tray, Layout Selector, Settings, Keymap, and About/License UI.


## 3. Current Suborno TSF alignment with BornoTSF

- **Pinned upstream profile identity**: At pinned BornoTSF commit `2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5`, `TEXTSERVICE_LANGID` is `MAKELANGID(LANG_BANGLA, SUBLANG_BANGLA_BANGLADESH)` (`0x0845`); `LoadKeyboardLayout("00000409", ...)` supplies the US physical-keyboard table, not the profile language ID. This differs from Suborno's English-US-only `0x0409` profile contract.
- **CI evidence boundary**: GitHub Actions run `49246691410` passed real Top Bar typing, but its uploaded E2E reports identify `LANGID=0x0845`. It therefore does not verify the current `0x0409` profile behavior in an English-only language list.
- **Intentional parity limits**: Upstream registers `GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT` and publishes an `ITfLangBarItemButton`; Suborno omits these per the no-TSF-taskbar-indicator requirement. Upstream also documents Boost.Regex for National/Probhat; Suborno keeps its zero-external-dependency C++23 implementation. These are explicit product-contract differences, not 1:1 source parity.
- **Language ID**: `TEXTSERVICE_LANGID` resolves to English (United States), `0x0409`. Suborno registers all five profiles under this existing language only.
- **Profile set**: Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat each have an independent TSF profile GUID and remain selectable from Suborno.
- **Physical keyboard mapping**: the TSF input handler uses `LoadKeyboardLayoutW("00000409", KLF_NOTELLSHELL)` as the built-in US keyboard HKL and `MapVirtualKey`/`ToUnicodeEx` for physical key translation.
- **Key input path**: `ITfKeyEventSink` classifies keystrokes and requests read/write TSF edit sessions with `TF_ES_ASYNCDONTCARE | TF_ES_READWRITE`, while using the portable C++23 Suborno engine.
- **Registration lifecycle**: profile registration, profile-state inspection, and unregistration are scoped to the five Suborno profiles under English (United States), `0x0409`. No cross-language profile migration or cleanup is performed.
- **Font packaging**: Noto Sans Bengali is bundled with its OFL 1.1 license and installed as a Windows font, independently of Windows language/profile registration.
