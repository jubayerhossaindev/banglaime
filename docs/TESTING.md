# Testing and Verification

Suborno IME uses a layered verification model: portable C++23 engine tests, Windows x64 native TSF/COM and installer tests, and interactive desktop typing acceptance. A successful compile is not evidence that text is entered correctly through a real TSF text store.

## Current build target: 1.0.8

The root CMake project is the canonical build and test entry point. It uses C++23 and the current source tree under src/core, src/application, src/infrastructure, src/presentation, and src/platform.

The Windows installer registers exactly one TSF profile, `{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}`, under the **Bangla (Bangladesh)** identity (LANGID `0x0845`). The five layouts (Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), Probhat) all run on that profile, selected via the `CurrentLayout` registry value; legacy per-layout GUIDs `...E502`-`...E505` must be absent after install/upgrade and after uninstall. It does not install a Bengali language pack; Windows may show a Bangla (Bangladesh) input entry for the profile, removed on uninstall.

## Portable C++23 verification

The root CTest suite contains:

- SubornoUnitAndRegression — phonetic engines, pinned upstream differential checks (Avro/Borno/fixed layouts), Khipro golden key-space digests, Unicode, fixed layouts, composition, IME integration, and golden corpus.
- khipro_port_regression — portable Khipro parser/port regression.
- phonetic_layout_regression — National and Probhat layout regressions.
- engine_platform_independence — CMake architecture-boundary check.

The optional fuzz target is available only when SUBORNO_BUILD_FUZZERS=ON with Clang on a non-Windows host. AddressSanitizer/UndefinedBehaviorSanitizer and GCC-compatible coverage instrumentation are opt-in CMake options; their results must be reported separately from the default suite.

Run the default Linux suite:

    cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build/linux --parallel
    ctest --test-dir build/linux --output-on-failure --verbose

Run the additional strict GCC C++23 build and CTest suite:

    bash scripts/run_tests.sh

The script uses the canonical root CMake project and a separate clean build directory. It does not maintain a second manually curated source-file list.

## Windows x64 verification

The Windows MSVC pipeline builds the x64 TSF server, desktop host, native test tools, and full custom native installer. Its gates include:

- MSVC C++23 build with warnings treated as errors and CTest.
- No-en-US-prerequisite install/uninstall tests.
- Required COM export checks for the staged TSF DLL.
- Native TSF activation verification for the single profile GUID under LANGID 0x0845, with all four user-facing layouts typed via registry layout selection and legacy GUIDs rejected/absent.
- Installer compile and package verification.
- Fresh install and uninstall, including user-data preservation and TSF cleanup checks.

The Windows Clang pipeline independently configures, builds, and runs CTest with the pinned Clang toolchain.

## Desktop typing acceptance

The interactive Windows E2E script exercises real keyboard input, not calls to the transliteration engine. The current automated matrix targets all four user-facing layouts in:

- Notepad text files.
- Chrome input and textarea controls.
- Microsoft Edge input and textarea controls.
- VS Code text files.
- Windows Terminal PowerShell input.
- WordPad rich-text typing in its dedicated Windows Server job.

A separate Top Bar path physically clicks the Top Bar layout menu, chooses a layout, verifies the active single TSF profile plus the registry `CurrentLayout`, and checks resulting Bengali Unicode text in the desktop-app matrix. National and Probhat are selected through their Normal submenu entries. The same script verifies single-profile registration (legacy GUIDs absent), the optional/default-off language indicator choice (`HideLanguageIndicatorOptIn=0`, no capture; seeded opt-in leg applies legacy+Hidden in the installer job), and a per-app regression: with Windows per-app input enabled (via `SPI_SETTHREADLOCALINPUTSETTINGS`, persisted in `UserPreferencesMask`), another app is foreground first and a fresh Notepad must then type Bengali without layout re-selection.

Microsoft Word Desktop is tested only when Word is installed on the runner. Hosted-runner availability is not assumed. A blocked or unavailable application must be reported as BLOCKED, not silently counted as PASS.

## Commit-specific evidence and release gates

Use the GitHub Actions runs for the exact commit proposed for release. A passing run from an earlier commit does not validate later changes.

| Gate | Required evidence |
|---|---|
| Formatting | Pinned clang-format check passes for all C++ source and test files. |
| Static analysis | Clang-tidy completes without reported errors or warnings. |
| Linux | Canonical C++23 build and all configured CTest tests pass. |
| Windows MSVC | x64 TSF/COM, desktop host, native tools and CTest pass. |
| Windows Clang | Independent x64 configure, build and CTest pass. |
| Security | Security workflow passes on the reviewed commit. |
| CodeQL | CodeQL workflow passes on the reviewed commit. |
| Installer | Custom native setup packages, embedded payload verifies, and the expected x64 installer exists. |
| No language prerequisite | Setup installs and uninstalls cleanly when en-US/US keyboard are absent from the user language list, without modifying it. |
| TSF profile | Only `...E501` registers/activates under Bangla (Bangladesh) identity 0x0845; legacy `...E502`-`...E505` absent; five layouts type via registry layout; indicator optional/default-off (opt-in leg: legacy+Hidden, restore on uninstall); per-app foreground activation passes. |
| Real typing | All required interactive E2E tests report verified Bengali Unicode output. |
| Upgrade/uninstall | Install, upgrade/reinstall, uninstall, COM/TSF cleanup and preservation of user data pass. |
| Manual desktop acceptance | Windows 10/11 checks cover supported editors, browsers, terminal, DPI and accessibility behavior. |
| Signing | Authenticode signing is verified only when a trusted publisher certificate and timestamp are available. |

The GitHub-hosted tests do not prove behavior on every end-user Windows installation, display scale, keyboard configuration, accessibility tool, or editor version. Keep those limitations explicit in the release record.
