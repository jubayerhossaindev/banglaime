# Third-Party Notices

Suborno IME is distributed under the GNU General Public License v3.0 or
later (`GPL-3.0-or-later`); see the root `LICENSE` file. It incorporates
the third-party material below. The full compliance record, including
compatibility notes and open items, is in `docs/LICENSE_COMPLIANCE.md`.

## BornoTSF

- **What:** TSF structure, layouts, dictionary loading, and icons forming
  the derivative foundation of Suborno (`src/`, `apps/`).
- **Origin:** Copyright (C) 2026 Jayed Ahsan Saad —
  https://github.com/JayedAhsan/BornoTSF
- **License:** GNU General Public License v3.0 or later
  (`GPL-3.0-or-later`).

## borno-lite

- **What:** Legacy layout files `resources/layouts/legacy/Borno.kbl`,
  `resources/layouts/legacy/Borno-Encoding.kbl`, and
  `resources/layouts/legacy/National.kbl`, and images
  `resources/images/borno_lite.png` and
  `resources/images/close_icon.png`. These are byte-identical copies from
  borno-lite.
- **Origin:** https://github.com/JayedAhsan/borno-lite
- **License:** GNU General Public License v3.0 (`GPL-3.0`), per the
  borno-lite root `LICENSE` file.

## cppAvroPhonetic

- **What:** Avro Phonetic transliteration rules used by the phonetic
  engine; upstream reference copy in
  `tests/upstream_reference/AvroPhonetic.hpp`.
- **Origin:** Copyright (C) 2014-2015 Muhammad Mominul Huque, based on
  Avro Phonetic by Dr. Mehdi Hasan Khan / OmicronLab.
- **License:** GNU General Public License v3.0 or later
  (`GPL-3.0-or-later`), per the upstream source header. (Earlier Suborno
  documentation incorrectly described this as Mozilla Public License;
  that has been corrected.)

## Khipro MIM specification

- **What:** `resources/layouts/phonetic/bn-khipro.mim`.
- **Origin:** Copyright (C) 2024 rank_coder, per the header inside the
  `.mim` file.
- **License:** MIT License. The copyright and permission notice are
  preserved in the file header. (Earlier Suborno documentation
  incorrectly described this as GPL; that has been corrected.)

## Auto-correct dictionary — provenance UNVERIFIED

- **What:** `resources/dictionaries/autocorrect.tsv` (compiled to `autocorrect.sbd`); the historical `ac.json` copies were removed.
- **Origin:** Not proven. Earlier documentation attributed it to
  an upstream GPL dictionary source, but no upstream repository,
  commit, or in-file license note has been recorded
  to verify that claim. Its status is **UNVERIFIED**; see
  `docs/LICENSE_COMPLIANCE.md` §3 for the required follow-up before a
  public release.

## Noto Sans Bengali (font)

- **What:** `resources/fonts/NotoSansBengali.ttf`.
- **Origin:** Copyright 2022 The Noto Project Authors —
  https://github.com/notofonts/bengali
- **License:** SIL Open Font License 1.1. Full text in
  `resources/fonts/OFL.txt`; summary in `LICENSES/FONT_LICENSES.md`.

## Toolchain libraries

The C++23 standard library and Windows SDK headers are system libraries
under the GPLv3 Section 1 System Library Exception. Boost was previously
previously used and has been removed; Suborno has no third-party
C++ library dependencies (`vcpkg.json` declares none).

## Suggestion lexicon data

- **AI4Bharat Aksharantar** (Bengali, manually collected AK-Freq rows):
  Creative Commons Attribution 4.0 (CC BY 4.0).
  https://huggingface.co/datasets/ai4bharat/Aksharantar
  Citation: Madhani et al., "Aksharantar: Towards building open
  transliteration tools for the next billion users", 2022.
- **BanglaTLit** (aggregated word-pair and next-word counts only; raw
  sentences are not redistributed): MIT License, Copyright (c) 2024
  Aplycaebous. https://github.com/farhanishmam/BanglaTLit
- Wikidata transliteration rows via Aksharantar: CC0.

Derived tables: `resources/suggestion/lexicon.tsv`,
`resources/suggestion/nextword.tsv` (provenance and upstream hashes in
`resources/suggestion/provenance.json`).
