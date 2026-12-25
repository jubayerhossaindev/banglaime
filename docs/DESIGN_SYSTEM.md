<!-- SPDX-FileCopyrightText: 2026 Suborno IME Authors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Suborno design system

Owner decision 2026-12-25: full UI/UX redesign on one design system,
with every window keeping its existing structure 100% — same screens,
same options, same keys, same flow. Only the skin is modern. No new
feature, key or screen is added and none is removed (Borno stays
unoffered, as decided earlier the same day).

## Themes

Exactly three themes are offered: **Light**, **Dark** and **Green**.
Saved legacy themes migrate to the nearest offered theme (light legacy
themes to Light, dark legacy themes to Dark); enum values never
change. See `kUserFacingThemes` and `MigrateTheme` in
`src/core/common/Types.h`.

## Tokens

One token set lives in `src/platform/windows/Theme.h`:

- Colour tokens per theme: `windowBg`, `cardBg`, `surfaceBg`,
  `surfaceHover`, `surfaceActive`, `accent`, `accentText`, `border`,
  `subtleBorder`, `textPrimary`, `textSecondary`, checkbox/slider
  tokens, `surfaceDisabled`, `textDisabled`, plus brand/component
  tokens `brandRed`, `brandGreen`, `danger`, `keyBg`, `keyBorder`,
  `keyText`, `keySubText`, `selectedBg`, `selectedText`, `focusRing`.
- Spacing/radius/size tokens in `suborno::tsf::design` (96-DPI logical
  pixels): space 4/8/12/16/24, radius 6/10/14/pill, Top Bar height 40,
  menu row 30, candidate row 34, minimum target 32.

Every surface draws from these tokens: Top Bar, layout menu, Settings,
candidate popup, on-screen keyboard, Welcome, About, Layout Editor.

## Components and states

- **Top Bar**: compact pill, no empty space; red/green স logo at the
  left, layout name (or only red "English" when English), gear, close.
- **Layout menu**: Avro with green tick, Khipro, National, Probhat,
  English, Keyboard Layout Editor. No Borno.
- **Settings**: same tabs and options; cards and toggle switches;
  labels never clip; theme selector offers Light/Dark/Green only.
- **Candidate**: vertical list under the caret, numbers 1-6, selected
  row highlighted, list follows typing and the caret, light fade/slide
  animation (the existing Sliding Effect setting), rounded corners,
  shadow.
- **On-screen keyboard**: same keys as before; ENG/বাংলা large pills,
  wide rounded keys with gaps and shadow, English letter large in the
  centre, Bangla letter small in the corner.
- **Welcome/About**: স logo, "সুবর্ণ", slogan "ভাষা আমার অধিকার,
  লেখা আমার শক্তি". No shortcut text on Welcome.
- States everywhere: default, hover, pressed, keyboard focus ring,
  selected, disabled.

## Logo

One logo everywhere: red left half / green right half circle with a
white dental স. At 16/24 px the halves merge into a solid green circle
with a white স so it stays readable. The same artwork feeds the EXE,
installer, shortcuts, tray, Top Bar, Settings, About, Welcome,
uninstall entry and the `.sbd` file icon (16/24/32/48/256 in one
`.ico`, generated at build time).

## Accessibility proof

`tests/unit/theme/test_theme_contrast.cpp` checks every readable
text/background pair in all three themes against WCAG AA (>= 4.5:1):
accent, primary text on window/card, secondary text, danger, OSK key
letters and corner letters, candidate selected row. Measured ratios
are recorded in the redesign report; the test is the gate.

Native only: no new dependency or runtime, no hook, no injection.
Painting stays GDI with buffered paint so a 4 GB PC stays light.

## Update notification

- Top Bar gear-এ ছোট লাল badge, শুধু নতুন version সত্যিই জানা থাকলে।
- Tray notification শান্ত বাংলায়, ভয়ের লেখা নয়।
- Settings General-এ update card: প্রথমে ছোট সারাংশ, "বিস্তারিত দেখুন" চাপলে পুরো details সহজ বাংলায় — কোন version থেকে কোন version, কী কী নতুন, কী ঠিক হয়েছে, size কত, restart লাগবে না, settings আর শেখা শব্দ থাকবে, পরে করলে কী হবে, উদাহরণসহ। Technical শব্দ নয়।
- "পরে মনে করাও" ৭ দিন চুপ, "এখন update" শুধু user চাপলেই। জোর করে download/install নয়। Offline হলে চুপ।
- আসল update server এখনো নেই: host পাশে `update-manifest.txt` থাকলে তবেই UI দেখায়, না থাকলে কোনো মিথ্যা দাবি নয়। Network DLL-তে কখনো নয়, host-এ সীমিত।
- Internet থাকলে host নিজে version check করে (শুরুতে + ৬ ঘণ্টা পরপর, GitHub Releases), নতুন থাকলে শান্ত notification auto show, বারবার বিরক্ত নয়, "পরে মনে করাও" মানা হয়, offline হলে চুপ। Privacy: শুধু version check, লেখা বা user তথ্য পাঠানো নয়।
