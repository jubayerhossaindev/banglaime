# Testing & Verification

Suborno IME uses three separate verification levels: portable C++23 engine tests, Windows x64 native build/integration tests, and interactive desktop acceptance. A successful compile alone is not evidence that typing works in a real TSF text store.

## Current registration contract

- All five Suborno TSF profiles register under Bangla (Bangladesh), LANGID `0x0845`.
- The five GUIDs map to Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), and Probhat.
- The built-in English (US) keyboard `00000409` is assigned as the substitute keyboard layout for each Bengali profile. This is not an English TSF profile alias.
- No hidden `0x0409` compatibility aliases are registered.
- `GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT` is part of the Borno support-category set.
- The native Language Bar item uses `GUID_LBI_INPUTMODE`, `TF_LBI_STYLE_SHOWNINTRAY`, and `ITfLangBarItemMgr::AddItem/RemoveItem`.
- The installer does not install a Bengali language pack or modify the user's preferred-language list.
- Noto Sans Bengali is a font asset, not a Windows language pack.

## Windows input-language requirement for runtime tests

Real typing tests must run with the Bengali TSF profile's language identity active (`0x0845`). Microsoft documents that `ITfInputProcessorProfileMgr::ActivateProfile` fails on a mismatched current input language unless `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` is supplied; with that flag, activation is deferred until the requested language is switched. The test harness therefore selects the Bengali TSF language before activating a profile. This is a test-session setting, not an installer action.

A test performed with English (`0x0409`) current and no Bengali language switch can validate registration and the expected activation refusal, but it cannot prove real Bengali TSF typing.

## Latest evidence and status

- Previous Run #444: Linux and Windows build/integration jobs passed; desktop mapping and WordPad typing failed under the earlier English-current-session test path.
- The failure report stated that the Bengali `0x0845` profile could not be activated while the current Windows input language remained unchanged.
- A new CI test step now asks TSF to set the current input LANGID to `0x0845` on the disposable hosted runner before real typing. Latest full CI must pass before claiming the updated E2E path works.

## Release gates

| Gate | Required evidence | Status |
|---|---|---|
| Linux C++23 engine tests | CMake build, CTest, direct g++ `-std=c++23 -Werror` suite | PASS in earlier run #444; latest head pending |
| Windows x64 strict build | MSVC C++23 /W4 /WX for engine, TSF, host and smoke test | PASS in earlier run #444; latest head pending |
| Windows CTest | All configured native tests pass | PASS in earlier run #444; latest head pending |
| COM DLL exports | Required exports verified by dumpbin | PASS in earlier run #444; latest head pending |
| Tray lifecycle | `--tray` starts and `--quit` exits | PASS in earlier run #444; latest head pending |
| Installer compilation | Suborno-Setup-x64.exe builds without warnings | PASS in earlier run #444; latest head pending |
| Profile registration | Five GUIDs exist only under Bengali `0x0845`; no `0x0409` alias root | CI check included; latest head pending |
| Substitute mapping | Each Bengali GUID maps to built-in US HKL `00000409` | CI check included; latest head pending |
| Language Bar | Support category, input-mode item, visibility and menu behavior | Source implemented; latest runtime verification pending |
| TSF typing smoke test | Five layouts type Bengali text with current input LANGID `0x0845` | Latest head pending |
| Desktop E2E | Notepad, browsers, VS Code, Windows Terminal and WordPad | Latest head pending |
| Upgrade/uninstall E2E | TSF profiles removed and reinstall succeeds without reboot | PASS in earlier run #444; latest head pending |
| Mixed-DPI and accessibility | Per-monitor DPI, UI Automation and keyboard-only checks | Pending desktop acceptance |
| Authenticode signing | Trusted publisher signature and timestamp | Pending signing certificate |

Hosted-runner Rich Edit tests validate a TSF text-store path. They do not replace acceptance in every editor, browser, mixed-DPI setup, or accessibility workflow.
