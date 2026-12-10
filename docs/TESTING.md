# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Latest automated acceptance evidence

### GitHub Actions run #75

- Commit: de6d1d61d760fd73af961479b9af01f57d3a8ba1 (PR #2 validation head).
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0, CMake 3.31.6, `-Wall -Wextra -Wpedantic -Werror`; CTest passed 30/30, and direct `g++ -std=c++23 -Werror` verification passed 24/24.
- Windows x64: MSVC C++23 `/W4 /WX`; native engine, SubornoTSF.dll, Suborno.exe, Windows CTest, and all required COM exports passed.
- Tray host `--tray` / `--quit` lifecycle passed.
- Inno Setup generated `Suborno-Setup-x64.exe`; the SHA-256 reported by this CI build was `13C552BD6F56F937ECDFF7B842E1F4FBDF2762734283314A84FC9C313B67162C`.
- Silent installation verified required binaries/assets, exact COM `InProcServer32` path, and all five TSF profiles registered under English (United States), `0x0409`.
- The installed TSF was exercised through a real Rich Edit 4.1 text store. Borno Phonetic (`ami ` → `আমি `), Avro Phonetic (`bangla ` → `বাংলা `), Khipro (`baxla ` → `বাংলা `), National (`hfQVf ` → `বাংলা `), and Probhat (`baLla ` → `বাংলা `) all passed.
- Live settings regression passed in the same TSF session: changing `ImeEnabled` externally to `false` caused the next key to pass through as raw ASCII; changing it back to `true` caused the next phonetic input to convert to Bangla before `OnKeyDown` processing.
- Elevated install/uninstall preserved a pre-existing `HKCU\Software\Suborno` sentinel value. Silent uninstall verified COM server and all five TSF profile registrations were removed. Both x64 binaries and installer artifacts uploaded successfully.
- The added strict dictionary JSON/UTF-8 regressions and malformed/nested Khipro MIM parser regressions passed in the 30-test Linux CTest suite and the 24-test direct strict verification script.
- Windows clipboard and GDI failure paths were hardened: clipboard success is only reported after `SetClipboardData` succeeds; `SetWindowRgn` failure releases the region; buffered painting and the candidate popup fall back safely when compatible DC/bitmap allocation fails.

### Engine, parser, and Win32 resource hardening

- Autocorrect JSON parsing now rejects unknown escapes, unescaped control characters, isolated UTF-16 surrogates, malformed UTF-8, trailing commas, trailing JSON data, and inputs over 16 MiB. A rejected reload preserves the previously loaded dictionary.
- Dictionary and Khipro MIM file reads enforce a 16 MiB limit, read exactly the previously checked file size, and reject concurrent file-size changes. Direct string-based parser entry points enforce the same limit.
- Khipro MIM parsing rejects unmatched closing parentheses, unsupported string escapes, and nesting deeper than 128 levels; malformed input fails rather than looping without consuming input.
- SyncType clipboard feedback is shown only after the clipboard accepts ownership of the text buffer; failed clipboard operations release their allocations.
- `SetWindowRgn` failure paths release the untransferred region. Buffered painting and the candidate popup use the target paint DC when compatible DC/bitmap allocation fails, and release partial GDI allocations safely.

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
| Linux C++23 engine tests | 30/30 | PASS (run #75) |
| Direct strict C++23 verification | `g++ -std=c++23 -Werror` | 24/24 PASS (run #75) |
| Windows x64 strict build | MSVC C++23 `/W4 /WX` | PASS (run #75) |
| Windows CTest | CTest success | PASS (run #75) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #75) |
| Tray lifecycle | `--tray` starts and `--quit` exits | PASS (run #75) |
| Installer compilation | `Suborno-Setup-x64.exe` generated | PASS (run #75) |
| Silent installation and file deployment | Required binaries and assets exist | PASS (run #75) |
| COM registration | CLSID, exact `InProcServer32` path and all five `0x0409` profiles | PASS (run #75) |
| TSF typing smoke test | Rich Edit 4.1, all five installed layouts and live settings refresh | PASS (run #75) |
| Silent uninstall | COM server and all five profiles removed | PASS (run #75) |
| Installer user-context handling | Elevated install/uninstall preserve a current-user registry sentinel; installer contains no `HKCU` or `{userappdata}` mutations | PASS (run #75) |
| Interactive application acceptance | Notepad, Word, browser and VS Code across all layouts | Pending manual desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending manual desktop acceptance |
| Upgrade/rollback matrix | Upgrade over a previous release and forced registration-failure rollback | Pending dedicated Windows tests |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The hosted-runner Rich Edit test proves that the installed TSF receives and converts keyboard input in that TSF-enabled text store, including settings changes observed before key classification. It does not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow. Elevated machine-wide setup and uninstall now deliberately leave per-user state to the user's Suborno session; CI verifies preservation of a current-user sentinel. Production sign-off still requires the remaining application, accessibility, DPI, upgrade/rollback, and signing gates above.
