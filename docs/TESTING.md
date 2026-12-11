# Testing & Verification

Suborno IME verification is split into portable engine tests, Windows integration tests, and interactive desktop acceptance. Source implementation is not treated as runtime proof.

## Historical automated acceptance evidence (previous profile-enabled build)

### GitHub Actions run #114

- Commit: `e93a44bb834102609e48d7534d582c467af912b8` (PR #2 validation head).
- Overall result: SUCCESS on Linux and Windows x64.
- Linux C++23: GCC 13.3.0; CTest passed 31/31 and standalone strict `g++ -std=c++23 -Werror` verification passed 31/31.
- Windows x64: MSVC C++23 `/W4 /WX`; engine, `SubornoTSF.dll`, `Suborno.exe`, CTest and required COM exports passed.
- Inno Setup generated the x64 installer; silent install and uninstall completed successfully.
- Exactly one Suborno TSF profile (`Suborno IME`) was registered under English (United States), `0x0409`. All four legacy layout-specific profile GUIDs were absent after installation.
- Rich Edit 4.1 typing passed for Borno, Avro, Khipro, National and Probhat while the same single Suborno profile remained active.
- **OSK input regression passed:** CI launched the real installed `Suborno.exe --osk`, clicked its A, M, I and Space keys with mouse input while Rich Edit retained keyboard focus, and verified the target editor received `আমি `. Focus remained on the Rich Edit control after each OSK click.
- The OSK now captures the external foreground editor and its focused child before the tray menu opens, restores that focus before injecting keys, and checks the full `SendInput` result. A second-instance `--osk` command is routed to the running tray host instead of opening Settings.
- Live settings regression, tray shutdown, COM cleanup and uninstall all passed. Elevated install/uninstall preserved both current-user registry and SHA-256-checked AppData file sentinels.
- Installer SHA-256: `1F37735EA36B93FE8C485AF0F7743C5649104C0EBAFCE4CF0B9CDA963912F1DF`.
- Installer size: 2,400,547 bytes (about 2.40 MB). The artifact is unsigned; Authenticode signing and acceptance in Word/File Explorer/browser remain release gates.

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

## English-only Windows installation policy (current build)

- The Windows build must not register or enable a Suborno TSF language profile. `RegisterProfile()` and `EnableLanguageProfile()` are forbidden in the current registration source.
- The Windows build must not register `GUID_TFCAT_TIP_KEYBOARD`. `RegisterCategories()` explicitly removes the category left by earlier Suborno builds.
- `RemoveAllWindowsInputProfiles()` calls `ITfInputProcessorProfileMgr::UnregisterProfile(..., TF_URP_ALLPROFILES)` during COM registration. All five GUIDs used by current and former builds are checked absent by the Windows installer and CI.
- `Suborno.exe` does not call `ActivateProfile()` at startup. The Windows input switcher must retain only the keyboard layouts already installed by the user, such as **English (United States) — US keyboard**.
- Borno, Avro, Khipro, National and Probhat remain portable C++23 engine mappings and regression-test cases; they are not registered Windows keyboards in this configuration.
- **Expected limitation:** because the Suborno TSF keyboard profile is deliberately removed, Windows TSF does not route external application keystrokes through Suborno. Bangla typing and TSF-based OSK injection in Word, Notepad, browsers and other external apps are intentionally unavailable in this English-only configuration.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | 31/31 | PASS (historical run #148; rerun current head) |
| Direct strict C++23 verification | `g++ -std=c++23 -Werror` | PASS (historical run #148; rerun current head) |
| Windows x64 strict build | MSVC C++23 `/W4 /WX` | Pending current English-only build |
| Windows CTest | CTest success | Pending current English-only build |
| COM registration | CLSID and exact `InProcServer32` path; all five Suborno profile GUIDs absent | Pending current Windows E2E |
| Windows keyboard category | No `GUID_TFCAT_TIP_KEYBOARD` registration remains for Suborno | Pending current Windows E2E |
| First-launch profile activation | No Suborno profile activation or registration at startup | N/A — intentionally removed |
| External-app TSF typing | No Suborno Windows keyboard profile | N/A — intentionally disabled by English-only requirement |
| TSF-based OSK typing | No Suborno Windows keyboard profile | N/A — intentionally disabled by English-only requirement |
| Silent uninstall | COM server, all Suborno profiles, HKCU settings, AppData and startup entry removed | Pending current isolated uninstall E2E |
| Installer user-context handling | Elevated install/uninstall preserve current-user registry and AppData sentinels | Pending current Windows E2E |
| Interactive Windows input list | Existing Windows keyboards remain; no Suborno entry added | Pending current Windows E2E |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending manual desktop acceptance |
| Upgrade/rollback matrix | Upgrade over previous profile-enabled build and verify old profiles disappear; registration rollback | Pending dedicated Windows test |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

The Rich Edit TSF typing evidence above belongs to earlier profile-enabled builds and does not apply to the current English-only configuration. Current CI must prove that Suborno does not add a Windows keyboard entry, while separately verifying the COM helper, Win32 tray host, portable C++23 tests and complete uninstall. The English-only behavior is intentional: external-app TSF typing is unavailable unless a Windows input profile is reintroduced, which would also reintroduce an input-switcher entry.
