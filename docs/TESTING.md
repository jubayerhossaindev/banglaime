# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Latest automated acceptance evidence

### GitHub Actions run #45

- Commit: e918309ecd1a3c6a1d7bd24249534b9e6783ac67 (main merge commit).
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0, CMake 3.31.6, `-Wall -Wextra -Wpedantic -Werror`; CTest and direct test script passed, 23/23.
- Windows x64: MSVC C++23 `/W4 /WX`; native engine, SubornoTSF.dll, Suborno.exe, Windows CTest, and all required COM exports passed.
- Tray host `--tray` / `--quit` lifecycle passed.
- Inno Setup generated `Suborno-Setup-x64.exe`; the SHA-256 reported by this CI build was `A020631535A0A38AEF00A8F359644445076D73CA618E01087F8B7AD60D40F06B`.
- Silent installation verified required binaries/assets, exact COM `InProcServer32` path, and all five TSF profiles registered under English (United States), `0x0409`.
- The installed TSF was exercised through a real Rich Edit 4.1 text store. Borno Phonetic (`ami ` → `আমি `), Avro Phonetic (`bangla ` → `বাংলা `), Khipro (`baxla ` → `বাংলা `), National (`hfQVf ` → `বাংলা `), and Probhat (`baLla ` → `বাংলা `) all passed.
- Silent uninstall verified COM server and all five TSF profile registrations were removed. Both x64 binaries and installer artifacts uploaded successfully.

### TSF and keyboard handling hardening in this change

- Read `GUID_COMPARTMENT_KEYBOARD_DISABLED` and `GUID_COMPARTMENT_EMPTYCONTEXT` from the active `ITfContext`, because these are context-scoped compartments.
- Pass the callback's active context into key classification instead of looking up an unrelated focused document manager.
- The Windows Rich Edit TSF smoke test establishes the editor's text-store/focus state before activating the layout profile. It then verifies that the requested profile is active and that the Rich Edit control owns foreground keyboard focus before sending keys. This avoids resetting the Rich Edit document manager after TSF profile activation.
- Optional TSF activation tracing is disabled unless `SUBORNO_TSF_DIAGNOSTICS` is set. The diagnostic path is cached once, so normal keystroke handling does not perform an environment lookup or file I/O.
- Failures preserve expected Bengali output and report diagnostics; the test does not convert a typing failure into a skip.

## English-only Windows installation

- TSF language ID: English (United States), `0x0409`.
- The five Suborno profiles are registered under the user's existing English input language.
- The installer and CI verify all five profile registry keys under `0x0409` and remove them on uninstall.
- A separate Bengali Windows language pack is not required.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | 23/23 | PASS (run #45) |
| Windows x64 strict build | MSVC C++23 `/W4 /WX` | PASS (run #45) |
| Windows CTest | CTest success | PASS (run #45) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #45) |
| Tray lifecycle | `--tray` starts and `--quit` exits | PASS (run #45) |
| Installer compilation | `Suborno-Setup-x64.exe` generated | PASS (run #45) |
| Silent installation and file deployment | Required binaries and assets exist | PASS (run #45) |
| COM registration | CLSID, exact `InProcServer32` path and all five `0x0409` profiles | PASS (run #45) |
| TSF typing smoke test | Rich Edit 4.1, all five installed layouts | PASS (run #45) |
| Silent uninstall | COM server and all five profiles removed | PASS (run #45) |
| Installer user-context handling | Resolve Inno Setup admin-mode `HKCU` warning and verify install/uninstall with alternate UAC credentials | Pending |
| Interactive application acceptance | Notepad, Word, browser and VS Code across all layouts | Pending manual desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending manual desktop acceptance |
| Upgrade/rollback matrix | Upgrade over a previous release and forced registration-failure rollback | Pending dedicated Windows tests |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The hosted-runner Rich Edit test proves that the installed TSF receives and converts keyboard input in that TSF-enabled text store. It does not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow. The current Inno Setup build also emits a non-fatal warning because the machine-wide administrator installer touches per-user `HKCU` state; it must be resolved and tested for alternate-credential UAC installs before a broad production release. Production sign-off also requires the remaining application, accessibility, DPI, upgrade/rollback, and signing gates above.
