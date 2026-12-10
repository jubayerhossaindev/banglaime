# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Latest automated acceptance evidence

### GitHub Actions run #52

- Commit: 2ba75a28f02f64577203410639d33ef97fc02891 (PR #2 validation head).
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0, CMake 3.31.6, `-Wall -Wextra -Wpedantic -Werror`; CTest and direct test script passed, 23/23.
- Windows x64: MSVC C++23 `/W4 /WX`; native engine, SubornoTSF.dll, Suborno.exe, Windows CTest, and all required COM exports passed.
- Tray host `--tray` / `--quit` lifecycle passed.
- Inno Setup generated `Suborno-Setup-x64.exe`; the SHA-256 reported by this CI build was `DFD1D65A3F19BC03694E1A108BEAFD3E54F23F8CB99C34014750E9D1063F836D`.
- Silent installation verified required binaries/assets, exact COM `InProcServer32` path, and all five TSF profiles registered under English (United States), `0x0409`.
- The installed TSF was exercised through a real Rich Edit 4.1 text store. Borno Phonetic (`ami ` → `আমি `), Avro Phonetic (`bangla ` → `বাংলা `), Khipro (`baxla ` → `বাংলা `), National (`hfQVf ` → `বাংলা `), and Probhat (`baLla ` → `বাংলা `) all passed.
- Live settings regression passed in the same TSF session: changing `ImeEnabled` externally to `false` caused the next key to pass through as raw ASCII; changing it back to `true` caused the next phonetic input to convert to Bangla before `OnKeyDown` processing.
- Elevated install/uninstall preserved a pre-existing `HKCU\Software\Suborno` sentinel value. Silent uninstall verified COM server and all five TSF profile registrations were removed. Both x64 binaries and installer artifacts uploaded successfully.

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
| Linux C++23 engine tests | 23/23 | PASS (run #52) |
| Windows x64 strict build | MSVC C++23 `/W4 /WX` | PASS (run #52) |
| Windows CTest | CTest success | PASS (run #52) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #52) |
| Tray lifecycle | `--tray` starts and `--quit` exits | PASS (run #52) |
| Installer compilation | `Suborno-Setup-x64.exe` generated | PASS (run #52) |
| Silent installation and file deployment | Required binaries and assets exist | PASS (run #52) |
| COM registration | CLSID, exact `InProcServer32` path and all five `0x0409` profiles | PASS (run #52) |
| TSF typing smoke test | Rich Edit 4.1, all five installed layouts and live settings refresh | PASS (run #52) |
| Silent uninstall | COM server and all five profiles removed | PASS (run #52) |
| Installer user-context handling | Elevated install/uninstall preserve a current-user registry sentinel; installer contains no `HKCU` or `{userappdata}` mutations | PASS (run #52) |
| Interactive application acceptance | Notepad, Word, browser and VS Code across all layouts | Pending manual desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending manual desktop acceptance |
| Upgrade/rollback matrix | Upgrade over a previous release and forced registration-failure rollback | Pending dedicated Windows tests |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The hosted-runner Rich Edit test proves that the installed TSF receives and converts keyboard input in that TSF-enabled text store, including settings changes observed before key classification. It does not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow. Elevated machine-wide setup and uninstall now deliberately leave per-user state to the user's Suborno session; CI verifies preservation of a current-user sentinel. Production sign-off still requires the remaining application, accessibility, DPI, upgrade/rollback, and signing gates above.
