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

The reference is pinned to upstream commit
[2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5](https://github.com/JayedAhsan/BornoTSF/commit/2a4c96f46d4558c70fa241ab5ce6e4f3b78922a5).
The port targets **observable behavioral parity**, not preservation of upstream defects,
unsafe deployment practices, or its C++17/Boost implementation.

- **Language identity**: `TEXTSERVICE_LANGID` is
  `MAKELANGID(LANG_BANGLA, SUBLANG_BANGLA_BANGLADESH)` (`0x0845`), matching
  upstream BornoTSF.
- **Profile set**: five independent profiles map to Borno Phonetic, Avro Phonetic,
  Khipro, National (Jatiyo), and Probhat. Each registration uses the existing
  built-in US keyboard HKL `00000409` as its substitute; this is not an English
  TSF profile alias.
- **Support categories**: all seven upstream categories are registered, including
  keyboard, display attributes, secure mode, COM-less, input-mode compartment,
  immersive support, and system-tray support.
- **COM/TSF surface**: Suborno exposes the corresponding text-service, thread
  manager, edit, key, composition, display-attribute, active-language-profile,
  thread-focus, function-provider, and preferred touch-keyboard interfaces.
- **Language Bar**: the native item uses `GUID_LBI_INPUTMODE`, button/shown-in-tray
  style, `ITfLangBarItemMgr::AddItem/RemoveItem`, sink notifications, and
  keyboard-open/conversion compartment subscriptions. Startup profile discovery
  now uses `ITfInputProcessorProfiles::GetActiveLanguageProfile(SubornoTSFCLSID, ...)`,
  matching the upstream service-specific startup query.
- **Language Bar actions**: the popup exposes the five enabled layout choices,
  Settings, keyboard-layout guide, project link, About, and IME enable/disable.
  Settings/About requests are routed to the existing single-instance native host.
- **Activation**: only a valid Suborno profile GUID under LANGID `0x0845` selects
  a Suborno layout. Layout switching commits/clears the outgoing composition
  before applying the new setting. Failed required Language Bar initialization
  fails TSF activation rather than silently leaving a partially initialized TIP.
- **Registration lifecycle**: registration, profile enablement, category
  registration, rollback, and unregistration cover the five Suborno profiles
  under `0x0845`; no hidden `0x0409` aliases are created.
- **Deployment differences**: Suborno keeps the x64 TSF DLL and native host in the
  application directory and uses Inno Setup; it does not copy binaries into
  System32/SysWOW64, install a Bengali language pack, or edit the user's language
  list. The user must have/select the Windows Bangla (Bangladesh) input locale
  for a `0x0845` TSF profile to activate.
- **Engine differences**: the C++23 engine replaces upstream Boost-based fixed
  layout processing and addresses defects documented in section 2.4. These are
  deliberate correctness/portability improvements, not parity gaps.

## 4. Parity status and verification boundary

| Area | Source-level status | Runtime evidence required |
|---|---|---|
| Profile identity, five GUIDs, US substitute, seven support categories | Implemented to the pinned upstream contract | Windows registry/profile registration tests on the exact PR head |
| COM interfaces and activation lifecycle | Implemented; startup query and required Language Bar failure handling aligned | Exact-head Windows build and activation/deactivation E2E |
| Language Bar item and menu actions | Implemented in native Win32/TSF | Actual Windows Language Bar visibility, click, menu actions, focus and compartment behavior |
| Five typing layouts | C++23 layout engines and regression corpus exist | Real keyboard Unicode readback for all five layouts in supported desktop apps |
| Top Bar layout selection | Native host has the layout selector; E2E assertions were updated | Physical click → actual selected layout → Unicode readback |
| Install/upgrade/uninstall | Native Inno Setup and cleanup flows exist | Exact-head fresh install, locked-DLL upgrade, uninstall/reinstall E2E |
| Windows 10/11, mixed DPI, touch keyboard, accessibility | Not certified by the current source review | Separate OS-version, mixed-DPI, UI Automation and touch-keyboard acceptance |

**Do not call the port 100% or production-ready based on source inspection or a
successful compile.** The exact current PR head must pass all required Windows
jobs, the Language Bar must be exercised in an interactive desktop, and the
remaining OS-version/accessibility gates must be completed. Any failed or
cancelled workflow is not a PASS.

