# License & Attribution Compliance — Suborno IME

This document records the license and attribution status of Suborno IME and
the third-party material bundled with it, based on the actual license files
and source headers in each upstream project. It is a compliance record, not
legal advice.

## 1. Applicable licenses

| Component / source | Origin | License | Status |
|---|---|---|---|
| **Suborno IME** (`src/`, `apps/`, `installer/windows/`) | Original Suborno architecture + BornoTSF derivative work | **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**; full text in the root `LICENSE` file | PASS |
| **BornoTSF** foundation (TSF structure, layouts, dictionary loading, icons) | Copyright (C) 2026 Jayed Ahsan Saad (`https://github.com/JayedAhsan/BornoTSF`) | `GPL-3.0-or-later` | PASS — attribution and copyright notices preserved |
| **borno-lite** legacy layouts (`resources/layouts/legacy/Borno.kbl`, `Borno-Encoding.kbl`, `National.kbl`) and images (`resources/images/borno_lite.png`, `resources/images/close_icon.png`) | `https://github.com/JayedAhsan/borno-lite`; these files are byte-identical copies from borno-lite | `GPL-3.0` (borno-lite root `LICENSE`) | PASS — attribution recorded here, in `LICENSES/THIRD_PARTY_NOTICES.md`, and in the About dialog |
| **cppAvroPhonetic** (Avro Phonetic transliteration rules; see also `tests/upstream_reference/AvroPhonetic.hpp`) | Copyright (C) 2014-2015 Muhammad Mominul Huque, based on Avro Phonetic by Dr. Mehdi Hasan Khan / OmicronLab | `GPL-3.0-or-later` (per the upstream source header; it is **not** Mozilla Public License) | PASS — copyright header preserved verbatim |
| **Khipro MIM specification** (`resources/layouts/phonetic/bn-khipro.mim`) | Copyright (C) 2024 rank_coder (per the header inside the `.mim` file) | **MIT** (not GPL) | PASS — copyright and MIT permission notice preserved in the file header and recorded here; the `KhiproEngine` interpreter executing it is clean-room Suborno code under `GPL-3.0-or-later` |
| **Auto-correct dictionary** (`resources/dictionaries/ac.json`, duplicate at `resources/entries/ac.json`) | Claimed in earlier revisions of this document to come from BornoTSF / the Avro community dictionary | Claimed `GPL-3.0-or-later` | **UNVERIFIED** — see §3 |
| **Noto Sans Bengali** (`resources/fonts/NotoSansBengali.ttf`) | Copyright 2022 The Noto Project Authors (`https://github.com/notofonts/bengali`) | SIL Open Font License 1.1 (`resources/fonts/OFL.txt`; see also `LICENSES/FONT_LICENSES.md`) | PASS — original license included and installed |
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
- The GPL-3.0 borno-lite files and the GPL-3.0-or-later upstream
  cppAvroPhonetic material are compatible with Suborno's
  GPL-3.0-or-later distribution.
- The root `LICENSE` file contains the full verbatim text of the GNU
  General Public License Version 3 (29 June 2007). The Inno Setup
  installer (`installer/windows/suborno_installer.iss`) sets
  `LicenseFile` to `LICENSE` and installs `LICENSE` alongside the
  binaries so every recipient receives the license terms.
- SPDX headers: many C++ source/header files carry
  `// SPDX-License-Identifier: GPL-3.0-or-later`, but coverage is not yet
  complete across `src/`, `apps/`, and `tests/`. Completing SPDX coverage
  is tracked as a separate follow-up change; absence of a header does not
  change the license of a file, which is governed by the root `LICENSE`
  and any preserved upstream notices.
- Per-icon provenance under `resources/icons/` is not yet documented
  icon-by-icon; the icons are treated as BornoTSF-derived GPL material.

## 3. Auto-correct dictionary provenance (UNVERIFIED)

`resources/dictionaries/ac.json` has no provenance or license note inside
the file, and no upstream commit or source has been recorded for it.
Earlier revisions of this document attributed it to "BornoTSF / Avro
community dictionary" under GPL-3.0-or-later, but that claim has **not**
been verified against an upstream source. Until provenance is proven
(upstream repository, commit, and license), its status is UNVERIFIED and
it should not be described as confirmed GPL material.

A second copy exists at `resources/entries/ac.json`. Why both copies are
kept, and which one the runtime actually loads, is not documented. Before
a public release: (1) prove or replace the dictionary's provenance, and
(2) remove the duplicate or document why both copies exist.

## 4. Distribution obligations under GPL-3.0-or-later

When distributing binary releases (`Suborno-Setup-x64.exe`, `Suborno.exe`,
`SubornoTSF.dll`):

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
