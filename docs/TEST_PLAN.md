# Suborno IME Test Plan

## 1. Portable C++23 engine and regression tests

The canonical test targets are declared by the root tests/CMakeLists.txt and tests/portable-layout/CMakeLists.txt. Avoid adding a second manually maintained list of production source files to a test runner.

### Unit tests

- Borno Phonetic — vowel/consonant mappings, conjuncts, upstream mapping parity, escapes, and regression cases.
- Avro Phonetic — standard transliteration rules, contextual behavior, autocorrect integration, pinned upstream differential tests, and explicitly documented upstream defects.
- Khipro — bn-khipro.mim loading, MIM parsing, state transitions, common input sequences, and exhaustive one-, two-, and three-key golden key-space digests (333,366 conversions pinned by SHA-256, verified against the former upstream differential before its removal).
- Unicode — UTF conversion, malformed sequences, Bengali code points, normalization, and grapheme processing.
- Fixed layouts — National (Jatiyo) and Probhat key mapping and typing-style behavior.
- Composition — composition lifecycle, commit/cancel, backspace and composition-state regressions.

### Integration and corpus tests

- IME engine integration — composition flow, layout switching, English passthrough and state preservation.
- Golden corpus — common words, conjunct-heavy sequences, proper nouns, sentences, mixed Bengali/English content, punctuation, digits and edge cases.

### Portable layout and architecture tests

- khipro_port_regression — portable Khipro parser/port regression against the checked-in bn-khipro.mim asset.
- phonetic_layout_regression — validate National and Probhat layout mappings.
- engine_platform_independence — reject prohibited dependencies from the portable src/core layer.
- Optional fuzz smoke — build and run the libFuzzer target only with Clang on a supported non-Windows host and SUBORNO_BUILD_FUZZERS=ON.

## 2. Static analysis and build matrix

- Pinned clang-format dry-run check for C++ source, headers and tests.
- clang-tidy on the portable core and tests with the actual CMake compilation database.
- Linux GCC/C++23 configure, build and complete CTest suite.
- Windows x64 MSVC/C++23 configure, build and complete CTest suite.
- Windows x64 Clang configure, build and complete CTest suite.
- Security workflow and CodeQL for the exact candidate commit.
- Optional ASan/UBSan and coverage builds are reported as separate evidence; they do not replace the default suite.

## 3. Windows TSF/COM and installer matrix

- Verify x64 COM exports in the staged TSF server.
- Verify that the registered COM server path points to the installed versioned DLL.
- Verify only the single Suborno profile GUID (`...E501`) is registered under the existing English (US) LANGID 0x0845, and legacy per-layout GUIDs (`...E502`-`...E505`) are absent after fresh install, upgrade, and uninstall.
- Verify that the installer installs and uninstalls cleanly when the en-US language and standard US keyboard input method 0409:00000409 are absent from the user language list, without modifying that list or the display language.
- Verify that no Bengali Windows language or Bengali language pack is installed by Suborno.
- Install, upgrade/reinstall and uninstall the application.
- Verify Restart Manager behavior when a process holds the TSF DLL; installation must fail safely when a file cannot be released and must not force-close unrelated applications.
- Verify COM/TSF cleanup and removal of application binaries; preserve HKCU preferences and AppData, remove only the matching SubornoIME Run command, and keep unrelated Run values and other-installation commands unchanged.
- Verify the installed TSF DLL is named SubornoIME.dll (no version in the filename) and that an upgrade removes any older versioned DLL.

## 4. Real desktop typing matrix

Use actual physical keyboard input into a real text control. For each layout, verify the expected Bengali Unicode string and preserve the complete diagnostic report.

| Application/control | Layouts |
|---|---|
| Notepad text files | Borno, Avro, Khipro, National, Probhat |
| Chrome input and textarea | Borno, Avro, Khipro, National, Probhat |
| Microsoft Edge input and textarea | Borno, Avro, Khipro, National, Probhat |
| VS Code text files | Borno, Avro, Khipro, National, Probhat |
| Windows Terminal PowerShell input | Borno, Avro, Khipro, National, Probhat |
| WordPad rich-text editor | Borno, Avro, Khipro, National, Probhat |

A separate Top Bar E2E must click the actual Top Bar layout zone, choose each layout (including National/Probhat Normal submenus), verify the active single TSF profile and registry `CurrentLayout`, and then type Bengali text into the application matrix. Do not use a test-only profile activation call as a substitute for verifying the Top Bar selection path. It must also verify the optional/default-off language indicator (unchanged after install; opt-in applies legacy+`ShowStatus=3` Hidden with previous values saved and restored on uninstall) and per-app foreground activation (other app foreground, then fresh Notepad types Bengali with Windows per-app input enabled and no layout re-selection).

Microsoft Word Desktop is included only when the runner has a licensed/installed Word executable. When unavailable, report BLOCKED and retain the missing-environment evidence. Do not mark it PASS.

## 5. Manual acceptance and release criteria

On supported Windows 10 and Windows 11 x64 installations, manually verify:

- Top Bar and tray menu layout selection; language bar indicator optional/default-off, opt-in in Suborno Settings, and the Windows Taskbar settings path.
- Session-wide selected-layout persistence when switching applications, including with Windows per-app input enabled (foreground app gets the single Suborno profile).
- Toggle shortcut Ctrl + Alt + B and English passthrough.
- Mixed-DPI positioning, high-DPI scaling and window focus.
- Keyboard-only operation, UI Automation names/roles/states and screen-reader behavior.
- Fresh install, upgrade, reinstall, uninstall and recovery after a failed DLL-unregister operation.
- Preservation of user preferences and custom dictionaries; remove only this installation's matching startup Run value without changing unrelated startup programs.

A release candidate is not Production Ready while a required automated test fails, a required E2E check is skipped/unverified, or a critical/high-severity defect remains open.
