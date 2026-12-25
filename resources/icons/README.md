# Icon provenance

## Suborno logo

`suborno.svg` is the master artwork: a circle split vertically into a
red (`#C62828`) left half and a green (`#0B7A43`) right half, with a
white dental স (U+09B8) centered on top. The স is embedded as a vector
path (the Noto Sans Bengali Bold glyph outline, SIL OFL 1.1 — the same
font family the installer ships), so the artwork renders identically
without a locally installed Bengali font.

`suborno.ico` is generated from it at build time by
`scripts/windows/generate_suborno_icon.ps1` (see
`cmake/SubornoIcon.cmake`) and used for the desktop app/tray, the TSF
DLL language-bar/profile icon, the installer, and the `.sbd` file
association. The script embeds base64 PNG renders at
256/128/64/48/32/24/16 px and assembles the ICO; the same renders are
kept next to the SVG as `suborno-<size>.png` source files.

**Small-size rule (optical adjustment):** at 16 and 24 px the red/green
split turns to mud, so those two sizes use a solid green (`#0B7A43`)
circle with a slightly larger, heavier white স (ExtraBold at 24 px,
Black at 16 px). Sizes 32 px and up use the split circle with the Bold
স at 53% of the canvas width.

### Regenerating the renders

The PNGs were rendered with Python + Pillow from the same geometry as
the SVG (supersampled 4–8×, then Lanczos-downscaled): draw the two
semicircles (or the solid green circle at 16/24 px), then center the
স glyph from Noto Sans Bengali (Bold / ExtraBold / Black per the rule
above) by its bounding box. After re-rendering, replace the
`$png<size>` base64 blocks in `scripts/windows/generate_suborno_icon.ps1`
(100 characters per line, CRLF) and the `suborno-<size>.png` files, and
verify each decoded PNG's dimensions match its variable name.

| File | What it is | Origin | License |
|---|---|---|---|
| `suborno.svg`, `suborno-<size>.png` | Red/green split-circle দন্ত্য স (U+09B8) app logo described above | Original Suborno artwork; স outline from Noto Sans Bengali Bold | `GPL-3.0-or-later`; glyph outline under SIL OFL 1.1 |
| `avro.ico`, `borno.ico`, `jatiyo.ico`, `khipro.ico`, `probhat.ico` | Per-layout language-bar icons (blue shield with অ/ব/জ/ক্ষ/প্র) | BornoTSF-derived (Copyright (C) 2026 Jayed Ahsan Saad, <https://github.com/JayedAhsan/BornoTSF>) | `GPL-3.0-or-later` |

The former `BornoTSF.ico` (blue shield with ব) is no longer used or
shipped: every surface that referenced it now uses the generated
split-circle স icon above. The five per-layout icons remain
BornoTSF-derived GPL material until own replacements are approved;
their attribution above and in `docs/LICENSE_COMPLIANCE.md` must be
preserved while they ship.

## SVG icon set (2026-12-26)

`suborno.svg` is the Figma primary app icon (128x128, green #077a3c,
red #c91d27, white dental স path), owner-supplied. Build-time PNG
renders `suborno-{16,20,24,32,48,64,128,256}.png` feed
`scripts/windows/generate_suborno_icon.ps1`, which packs the single
ICO used by EXE, shortcuts, tray, installer and uninstall. No
runtime SVG/WebView dependency.

`svg/` holds the 35 named Figma vector icons (settings, OSK, bug
report, contact, accessibility, privacy, update, uninstall,
export/import/reset, layout badges, wordmark, monochrome, ...).
They are native-geometry/resource sources: screens draw them with
Direct2D geometry or build-time renders, never as a whole-screen
image and never through a runtime SVG library. The 14 unnamed
source icons (svg_1..svg_14) are not copied until their real
names are proven from the Figma sheet/code; see the mapping audit.
