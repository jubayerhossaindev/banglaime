# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Latest automated acceptance evidence

### GitHub Actions run #92

- Commit: `8dde4b6d65491cb1ce0cf3ec5b8875e4c6ad9f41` (PR #2 validation head).
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0; CTest passed 31/31 and the standalone strict `g++ -std=c++23 -Werror` runner passed 31/31.
- Windows x64: MSVC C++23 `/W4 /WX`; native engine, `SubornoTSF.dll`, `Suborno.exe`, CTest and all required COM exports passed.
- The x64 Inno Setup installer was generated and the hosted Windows runner completed silent installation and uninstallation.
- Rich Edit 4.1 exercised all five installed profiles: Borno (`ami ` → `আমি `), Avro (`bangla ` → `বাংলা `), Khipro (`baxla ` → `বাংলা `), National (`hfQVf ` → `বাংলা `), and Probhat (`baLla ` → `বাংলা `).
- Live settings regression passed: external `ImeEnabled=false` passed raw ASCII; switching it back to `true` restored phonetic conversion.
- First-launch regression passed: the installed tray host launched in the test user's desktop session, and a separate verifier process confirmed Suborno Borno Phonetic was the active keyboard profile.
- The original tray process exited after `--quit`; bounded installer/uninstaller waits completed; COM and all five TSF profile registrations were removed.
- An HKCU registry sentinel and a SHA-256-checked file under the current user's `%APPDATA%\\Suborno` survived both elevated install and uninstall.
- Installer artifact SHA-256: `76b78dcc7bac04e53bec5274b87e9e206175c38fd6e3482365625aa933e9216a`.
- The installer is an unsigned CI artifact. Authenticode signing and interactive desktop acceptance remain release gates.

### GitHub Actions run #81

- Commit: fa08f6161574dbaa7984dc704c277b126a565bef (PR #2 validation head).
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0, CMake 3.31.6, `-Wall -Wextra -Wpedantic -Werror`; CTest and the standalone direct test runner each passed 31/31.
- Windows x64: MSVC C++23 `/W4 /WX`; native engine, SubornoTSF.dll, Suborno.exe, Windows CTest, and all required COM exports passed.
- Tray host `--tray` / `--quit` lifecycle passed.
- Inno Setup generated `Suborno-Setup-x64.exe`; the SHA-256 reported by this CI build was `26DC817D3ABBD5F04C4F4D715F179BD546F321C7FDF3B66E09173DC6569BAE05`.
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
- Khipro loads replacement specs into a staging engine and only swaps the active mappings after successful parsing; a rejected reload preserves the last known-good layout.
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
- Exactly one Suborno TSF profile is registered under the existing English input language.
- The app's five typing layouts are internal settings; they must never be registered as separate Windows input profiles.
- Installer and CI verify the single Borno-backed Suborno profile, reject all four legacy profile GUIDs, and remove the single plus legacy registrations on uninstall.
- A separate Bengali Windows language pack is not required.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | 31/31 | PASS (run #92) |
| Direct strict C++23 verification | `g++ -std=c++23 -Werror` | 31/31 PASS (run #92) |
| Windows x64 strict build | MSVC C++23 `/W4 /WX` | PASS (run #92) |
| Windows CTest | CTest success | PASS (run #92) |
| COM DLL exports | Four required exports verified by dumpbin | PASS (run #92) |
| Tray lifecycle | `--tray` starts and `--quit` exits | PASS (run #92) |
| Installer compilation | `Suborno-Setup-x64.exe` generated | PASS (run #92) |
| Silent installation and file deployment | Required binaries and assets exist | PASS (run #92) |
| COM registration | CLSID, exact `InProcServer32` path and all five `0x0409` profiles | PASS (run #92) |
| TSF typing smoke test | Rich Edit 4.1, all five installed layouts and live settings refresh | PASS (run #92) |
| Silent uninstall | COM server and all five profiles removed | PASS (run #92) |
| Installer user-context handling | Elevated install/uninstall preserve a current-user registry sentinel; static guards reject per-user registry and profile paths | PASS (run #92) |
| Per-user file preservation | SHA-256 checked `%APPDATA%\\Suborno` sentinel survives elevated install and uninstall | PASS (run #92) |
| First-launch activation | Fresh process confirms Borno Phonetic is active for the current desktop session after first app launch | PASS (run #92) |
| Tray shutdown | `--quit` waits for the original tray process and the process exits before uninstall | PASS (run #92) |
| Installer/uninstaller deadlines | CI fails and terminates processes that exceed bounded install/uninstall waits | PASS (run #92) |
| Interactive application acceptance | Notepad, Word, browser and VS Code across all layouts | Pending manual desktop acceptance |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending manual desktop acceptance |
| Upgrade/rollback matrix | Upgrade over a previous release and forced registration-failure rollback | Pending dedicated Windows tests |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The hosted-runner Rich Edit test proves that the installed TSF receives and converts keyboard input in that TSF-enabled text store, including settings changes observed before key classification. It does not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow. Elevated machine-wide setup and uninstall now deliberately leave per-user state to the user's Suborno session; CI verifies preservation of a current-user sentinel. Production sign-off still requires the remaining application, accessibility, DPI, upgrade/rollback, and signing gates above.
