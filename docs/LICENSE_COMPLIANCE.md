# License & Attribution Compliance — Suborno IME

This document records the license and attribution status of Suborno IME and
the third-party material bundled with it, based on the actual license files
and source headers in each upstream project. It is a compliance record, not
legal advice.

## 1. Applicable licenses

| Component / source | Origin | License | Status |
|---|---|---|---|
| **Suborno IME** (`src/`, `apps/`, `installer/windows/`) | Original Suborno architecture + BornoTSF derivative work | **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**; full text in the root `LICENSE` file and `LICENSES/GPL-3.0-or-later.txt` | PASS |
| **BornoTSF** foundation (TSF structure, layouts, dictionary loading, per-layout icons `resources/icons/{avro,borno,jatiyo,khipro,probhat}.ico`) | Copyright (C) 2026 Jayed Ahsan Saad (`https://github.com/JayedAhsan/BornoTSF`) | `GPL-3.0-or-later` | PASS — attribution and copyright notices preserved |
| **Suborno origami স icon** (`resources/icons/suborno.svg`; `suborno.ico` generated at build time) | Original Suborno artwork; used for the desktop app/tray, TSF language-bar/profile and installer icons, replacing the former BornoTSF-derived `BornoTSF.ico` (removed) | `GPL-3.0-or-later` | PASS — per-icon provenance in `resources/icons/README.md` |
| **borno-lite** legacy layouts (`resources/layouts/legacy/Borno.kbl`, `Borno-Encoding.kbl`, `National.kbl`) and images (`resources/images/borno_lite.png`, `resources/images/close_icon.png`) | `https://github.com/JayedAhsan/borno-lite`; these files are byte-identical copies from borno-lite | `GPL-3.0-only` (borno-lite root `LICENSE`) | PASS — attribution recorded here, in `docs/THIRD_PARTY_NOTICES.md`, and in the About dialog |
| **cppAvroPhonetic** (Avro Phonetic transliteration rules; see also `tests/upstream_reference/AvroPhonetic.hpp`) | Copyright (C) 2014-2015 Muhammad Mominul Huque, based on Avro Phonetic by Dr. Mehdi Hasan Khan / OmicronLab | `GPL-3.0-or-later` (per the upstream source header; it is **not** Mozilla Public License) | PASS — copyright header preserved verbatim |
| **Khipro MIM specification** (`resources/layouts/phonetic/bn-khipro.mim`) | Copyright (C) 2024 rank_coder (per the header inside the `.mim` file) | **MIT** (not GPL) | PASS — copyright and MIT permission notice preserved in the file header and recorded here; the `KhiproEngine` interpreter executing it is clean-room Suborno code under `GPL-3.0-or-later` |
| **Auto-correct dictionary** (`resources/dictionaries/autocorrect.tsv`) | Authored from scratch for Suborno; see `docs/AUTOCORRECT_WORDLIST.md` (previous list had unverified provenance and was replaced) | `GPL-3.0-or-later` | PASS — see §3 |
| **Noto Sans Bengali** (`resources/fonts/NotoSansBengali.ttf`) | Copyright 2022 The Noto Project Authors (`https://github.com/notofonts/bengali`) | SIL Open Font License 1.1 (`resources/fonts/OFL.txt`; see also `docs/FONT_LICENSES.md`) | PASS — original license included and installed |
| **Suggestion lexicon data** (`resources/suggestion/lexicon.tsv`, `nextword.tsv`; held-out sets in `tests/data/`) | AI4Bharat Aksharantar (manually collected rows, CC BY 4.0; Wikidata rows CC0) + BanglaTLit aggregated counts (MIT, Copyright (c) 2024 Aplycaebous); provenance in `resources/suggestion/provenance.json` | `CC-BY-4.0 AND MIT AND CC0-1.0` (lexicon), `MIT` (next-word/held-out sentences), `CC-BY-4.0` (held-out pairs) | PASS — attribution in `docs/THIRD_PARTY_NOTICES.md`, per-file annotations in `REUSE.toml` |
| **Standard C++23 STL & Windows SDK headers** | System / toolchain libraries | System Library Exception under GPLv3 Section 1 | PASS |
| **Boost (`boost::regex`)** | Previously required by the upstream codebase | **Removed** (replaced with a zero-dependency C++23 implementation) | NOT APPLICABLE |

No code, model, or dataset from Saadestion (CC BY-NC 4.0) is included in
Suborno. CC BY-NC material must not be merged into this GPL-3.0-or-later
project without the author's written permission or a clean-room
reimplementation; see the project license audit for details.

## 2. Compatibility verification

- The bundled Noto Sans Bengali font is redistributed under the SIL Open
  Font License 1.1. The unmodified license text is included at
  `resources/fonts/OFL.txt` and installed at
  `{app}\licenses\NotoSansBengali-OFL.txt`. Inno Setup registers it as a
  shared Windows font and deliberately leaves it installed on uninstall
  (`uninsneveruninstall`) so other programs that use it are not broken.
- The MIT-licensed Khipro MIM specification is compatible with distribution
  as part of this GPL-3.0-or-later work; its copyright and permission
  notice are preserved in `resources/layouts/phonetic/bn-khipro.mim`.
- The GPL-3.0-only borno-lite files and the GPL-3.0-or-later upstream
  cppAvroPhonetic material are compatible with Suborno's
  GPL-3.0-or-later distribution.
- The root `LICENSE` file contains the full verbatim text of the GNU
  General Public License Version 3 (29 June 2007). The Inno Setup
  installer (`installer/windows/suborno_installer.iss`) sets
  `LicenseFile` to `LICENSE` and installs `LICENSE` alongside the
  binaries so every recipient receives the license terms.
- REUSE / SPDX metadata: own code, build, script, and config files carry
  SPDX copyright and license tags in their own comment syntax; Markdown,
  JSON, binary, and data files — and third-party files whose notices are
  preserved verbatim instead of edited — are annotated in `REUSE.toml`.
  `LICENSES/` holds verbatim license texts only
  (`GPL-3.0-or-later.txt` and `GPL-3.0-only.txt`, both the actual GPLv3
  text identical to the root `LICENSE`; `MIT.txt`; `OFL-1.1.txt`;
  `CC-BY-4.0.txt`; `CC0-1.0.txt`), while the human-readable notices live
  in `docs/THIRD_PARTY_NOTICES.md` and `docs/FONT_LICENSES.md`.
  `reuse lint` (REUSE 3.3) is the verification gate for this coverage.
- Per-icon provenance is documented in `resources/icons/README.md`:
  the origami স icon is original Suborno artwork; the five per-layout
  icons remain BornoTSF-derived GPL material with attribution.

## 3. Auto-correct dictionary provenance

`resources/dictionaries/autocorrect.tsv` is now an own-authored list (386 entries)
written from scratch for Suborno; see `docs/AUTOCORRECT_WORDLIST.md` for
how it was created and verified. It replaces the previous 1,810-entry
list, whose provenance was UNVERIFIED (no source or license note in the
file, and the earlier BornoTSF / Avro community attribution was never
confirmed against an upstream source). The duplicate copy formerly at
`resources/entries/ac.json` has been removed.

## 4. Distribution obligations under GPL-3.0-or-later

When distributing binary releases (`Suborno-Setup-x64.exe`, `Suborno.exe`,
`SubornoIME.dll`):

1. Include the verbatim root `LICENSE` (GNU GPL v3) in the installer
   wizard and the installed application directory, and the Noto Sans
   Bengali OFL text in `{app}\licenses\`.
2. Preserve all copyright notices, modification notices, and the About
   dialog attribution to Suborno IME, Jayed Ahsan Saad (BornoTSF and
   borno-lite), Muhammad Mominul Huque / Dr. Mehdi Hasan Khan /
   OmicronLab (cppAvroPhonetic / Avro Phonetic), rank_coder (Khipro MIM
   specification, MIT), and The Noto Project Authors (Noto Sans Bengali,
   SIL OFL 1.1).
3. Provide the Complete Corresponding Source Code (including
   `CMakeLists.txt`, `src/`, `apps/`, `resources/`, `tests/`, `docs/`,
   `LICENSES/`, and `installer/windows/suborno_installer.iss`) alongside
   any binary distribution or via a written/hosted offer compliant with
   GPLv3 Section 6.
4. Never strip license headers or represent Suborno IME as proprietary
   software.
