# Figma screen + icon mapping (2026-12-26)

Light mode is the canonical layout/measurement/typography truth.
Dark and Green keep identical geometry; only design-token colours
change. No System theme. Product version 0.1.0 (০.১.০), DLL
`SubornoIME.dll`, no Borno user-facing, duplicate frames resolve
to one canonical design.

Sources (owner-supplied): 34 Stitch screens (`code.html` +
`screen.png`), 34 Figma-export SVG screens, 49 SVG icons.
HTML is measurement truth only; the product is native C++23
Win32/Direct2D/DirectWrite with no WebView/runtime SVG library.
SVG icons/illustrations become native geometry or build-time
ICO/PNG renders; whole screens are never one SVG/PNG image.

## Installer screens (760x800 window, crop 261,112 from board)

| Figma/Stitch | Native | Baseline | SSIM/diff |
| --- | --- | --- | --- |
| installer_01_welcome | apps/installer/main.cpp drawWelcome | tests/visual/baseline/installer/welcome.png | UNVERIFIED (CI screenshot pending) |
| installer_02_features | drawFeatures | features.png | UNVERIFIED |
| installer_03_installing | drawInstalling | installing.png | UNVERIFIED |
| installer_04_install_complete | drawDone | done.png | UNVERIFIED |
| installer_05_update_notification | drawUpdateNotification | update-notification.png | UNVERIFIED |
| installer_06_up_to_date | drawUpdate | update.png | UNVERIFIED |
| installer_07_uninstall | drawUninstall | uninstall.png | UNVERIFIED |

Flow: Welcome -> Features -> Installing -> Complete. Update
notification / up-to-date and uninstall are separate flows.

## App screens (v2_01..v2_26 + icon sheet = 27, total 34)

| Stitch | Native component | Status |
| --- | --- | --- |
| v2_01_welcome_quick_setup | apps/desktop/WelcomeWindow.cpp | audit FAIL same-to-same |
| v2_02_top_bar_layout_menu | Top Bar + language bar menu | audit FAIL |
| v2_03_unified_settings_hub | apps/desktop/SettingsWindow.cpp | audit FAIL |
| v2_04_data_privacy_confirmation | SettingsWindow privacy/help | UNVERIFIED |
| v2_05_osk_shift_candidate_popup | OskWindow + CandidateWindow | audit FAIL |
| v2_06_top_bar_english | Top Bar (canonical, duplicate -1 dropped) | audit FAIL |
| v2_07_settings_general | SettingsWindow (canonical) | audit FAIL |
| v2_08_settings_topbar | SettingsWindow (canonical) | audit FAIL |
| v2_09_settings_appearance | SettingsWindow + Theme | Light/Dark/Green, contrast audit FAIL parts |
| v2_10_osk_light | OskWindow | audit FAIL |
| v2_11_about | apps/desktop/AboutWindow.cpp | audit FAIL |
| v2_12_app_icon | resources/icons/suborno.svg + ICO | primary icon integrated |
| v2_13_bug_report | SettingsWindow help/bug | UNVERIFIED |
| v2_14_contact | SettingsWindow help/contact | UNVERIFIED, no invented email |
| v2_15_help | SettingsWindow help | UNVERIFIED |
| v2_16_privacy | SettingsWindow privacy | UNVERIFIED |
| v2_17_update | SettingsWindow update + installer update screens | UNVERIFIED |
| v2_18_suggestion_autocorrect | SettingsWindow input | UNVERIFIED |
| v2_19_candidate_count | SettingsWindow input | UNVERIFIED |
| v2_20_clear_learned_words | SettingsWindow input | UNVERIFIED |
| v2_21_reset_export_import | SettingsWindow data | UNVERIFIED |
| v2_22_default_layout | SettingsWindow general | UNVERIFIED |
| v2_23_top_bar_visibility | SettingsWindow topbar | UNVERIFIED |
| v2_24_osk_size | SettingsWindow OSK | UNVERIFIED |
| v2_25_accessibility | SettingsWindow accessibility | UNVERIFIED |
| v2_26_show_welcome_again | SettingsWindow general | UNVERIFIED |
| all_vector_icons_svg_sheet | resources/icons/svg/ | 35 named copied, 14 unnamed pending proof |

## Icons (49)

35 named icons are in `resources/icons/svg/` (primary-app-icon,
wordmark-logo, monochrome-outline, bangla/english tray badges,
avro, provat, unijoy, english-us, settings, general, appearance,
theme-contrast, topbar, keyboard-osk, checkmark, chevrons,
close-hide, drag-handle, search, help, privacy, privacy-lock,
bug-report, contact-mail, accessibility, toast, welcome-sparkles,
export, import, reset, update-download, uninstall-trash).
Primary icon also is `resources/icons/suborno.svg`; build-time
PNG renders 16/20/24/32/48/64/128/256 feed the single ICO for
EXE/shortcuts/tray/installer/uninstall.

svg_1..svg_14: FAIL/UNVERIFIED until the icon-mapping audit names
them from the sheet/code with proof; they are not guessed and not
silently dropped.

## Theme tokens

| Token | Light (Figma) | Dark | Green |
| --- | --- | --- | --- |
| background | #f5faf5 | #101613 | #06402a |
| surface/card | #ffffff | #18211c | #0b5a3a |
| ink | #17211a | #f2f7f3 | #ffffff |
| muted | #33413a | #a9bdb0 | #cdebda |
| border | #e4eee5 | #334139 | #1e7a52 |
| green accent | #067a3c/#0a7a3d | #2fbf71 | #35d07f |
| red accent | #e0232e | #ff6b6b | #ff8a80 |
| radius | 14 | 14 | 14 |

Geometry identical across themes; screenshot proof per theme is
UNVERIFIED until CI renders Light/Dark/Green side by side.

Icon audit result: svg_1 = Typing & Editor, svg_2..svg_13 = the
12 national motifs (doyel, tiger, shapla, shahid minar, ilish,
smritisoudha, flag, boat, parliament, alpana/jamdani, jackfruit,
ektara) — copied to resources/icons/svg/ with those names.
svg_14 remains UNVERIFIED (green tile, red circle ক, বাংলা text;
no sheet/code proof of which layout) and is not used or guessed.
Total in repo: 48 of 49 icons; 1 UNVERIFIED.
