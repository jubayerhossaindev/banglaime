# Implementation Plan — BornoTSF-aligned Suborno IME

This plan distinguishes implemented source changes from Windows runtime evidence. It is intentionally not a declaration of 100% completion.

## Current TSF parity work

| Area | Source state | Verification state |
|---|---|---|
| Bengali TSF identity | Five profiles under `0x0845`; compile-time assertion matches Borno's Bangladesh LANGID macro | Windows build and profile registry checks pending in latest workflow |
| Substitute keyboard | Built-in US `00000409` HKL assigned as substitute to each Bengali profile | Registration mapping test included in CI |
| English aliases | Hidden `0x0409` profile aliases removed | Registry-root negative assertion included in CI |
| Support categories | Borno's seven support categories, including `SYSTRAYSUPPORT` | Category test included in CI |
| Native Language Bar | `ITfLangBarItemButton`, `ITfSource`, `AddItem/RemoveItem`, visibility/focus state, open/conversion compartments | Compiles in previous Windows run; latest integration tests pending |
| Top Bar behavior | Updates shared layout/style settings; does not force-activate a sibling TSF profile | Needs end-to-end test with current Windows input LANGID `0x0845` |
| Installer | No English-language prerequisite; no language-list mutation; verifies Bengali `0x0845` profiles | Install/uninstall tests included in CI |
| Real typing | Rich Edit, desktop apps, and WordPad scripts prepared | Must pass under active Bengali TSF profile; no success claim yet |

## Windows TSF activation contract

BornoTSF registers a Bengali (Bangladesh) profile (`0x0845`) and assigns the built-in US keyboard (`00000409`) as its substitute. These identifiers serve different purposes. The substitute keyboard does not change the profile's language identity.

Windows TSF will not immediately activate a `0x0845` profile while another input LANGID, such as `0x0409`, is current. Using `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` defers activation until the requested language is selected; it does not provide immediate English-session activation. Accordingly, Suborno does not create hidden English aliases or force a profile switch from its host app.

The Suborno Top Bar changes the internal layout setting after the Bengali TSF profile is active. Users select the registered Bangla (Bangladesh) profile through the Windows input selector.

## Release acceptance

A release is not fully Production Ready until:
1. Windows x64 Release builds cleanly with warnings treated as errors.
2. Linux and Windows C++23 test suites pass.
3. COM exports, the five Bengali `0x0845` profiles, substitute mappings, support categories, and clean registration removal are verified.
4. The native Language Bar item is shown and interactive in the supported Windows versions.
5. The Inno Setup installer passes install, upgrade, uninstall, and retry tests without modifying the user language list or installing a Bengali language pack.
6. Real typing is verified in supported editors, browsers, WordPad/Word, terminal, mixed-DPI, and accessibility scenarios.
7. Release artifacts include reproducible SHA-256 checksums and GPL/third-party notices.
8. The release is signed with a trusted Authenticode certificate where a publisher certificate is available.

Do not mark a phase PASS solely because source files or automation scripts exist.
