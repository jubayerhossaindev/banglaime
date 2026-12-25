# Font Licenses

Suborno IME bundles one font:

## Noto Sans Bengali

- **File:** `resources/fonts/NotoSansBengali.ttf`
- **Copyright:** Copyright 2022 The Noto Project Authors
  (<https://github.com/notofonts/bengali>)
- **License:** SIL Open Font License, Version 1.1 (26 February 2007)

The complete, unmodified license text is included in this repository at
`resources/fonts/OFL.txt` (with the Noto copyright notice), and the
canonical SPDX text is at `LICENSES/OFL-1.1.txt`. This summary lives in
`docs/` because REUSE reserves `LICENSES/` for license texts only. The
installer also copies `resources/fonts/OFL.txt` to
`{app}\licenses\NotoSansBengali-OFL.txt` in the installed application
directory, so every recipient of the binary distribution receives the
font license and copyright notice as the OFL requires.

In summary, the OFL permits the font to be used, studied, modified, and
redistributed freely, including bundled with software, provided that:

- the font is not sold by itself;
- the copyright notice and license accompany every copy;
- derivative works do not use any reserved font names; and
- the font and any derivatives remain under the OFL and are not released
  under any other license.

This summary is not a substitute for the license text in
`resources/fonts/OFL.txt`, which governs.

The installer registers Noto Sans Bengali as a shared Windows font and
removes it on uninstall only when setup itself installed it and the
file hash still matches; a pre-existing or changed font is left alone
so other programs that use it are not broken.
