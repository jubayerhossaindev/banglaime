# License & Attribution Compliance — Suborno IME

## 1. Applicable Licenses

| Component / Source | Origin | License | Status |
|---|---|---|---|
| **Suborno IME** (`src/engine/*`, `src/tsf/*`, `src/app/*`, `installer/windows/*`) | Original Suborno architecture + BornoTSF derivative work | **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)** | PASS |
| **BornoTSF** foundation (TSF structure, `BornoPhonetic`, `National`, `Probhat`, `DictionaryLoader`, icons) | Copyright (C) 2026 Jayed Ahsan Saad (`https://github.com/JayedAhsan/BornoTSF`) | `GPL-3.0-or-later` | PASS — attribution & copyright notices preserved |
| **cppAvroPhonetic** (`AvroPhonetic` transliteration rules) | Copyright (C) 2014-2015 Muhammad Mominul Huque, based on Avro Phonetic by Dr. Mehdi Hasan Khan / OmicronLab | `GPL-3.0-or-later` | PASS — copyright header preserved verbatim |
| **Khipro MIM specification & engine** (`assets/layouts/bn-khipro.mim`, `KhiproEngine`) | Khipro Team (`bn-khipro.mim`) & BornoTSF `khipro-port` | `GPL-3.0-or-later` | PASS — attribution preserved |
| **Auto-correct dictionary** (`assets/dictionaries/ac.json`) | BornoTSF / Avro community dictionary | `GPL-3.0-or-later` | PASS |
| **Standard C++23 STL & Windows SDK headers** | System / Toolchain libraries | System Library Exception under GPLv3 Section 1 | PASS |
| **Noto Sans Bengali** (`assets/fonts/NotoSansBengali.ttf`) | Google Fonts / Noto Project Authors | SIL Open Font License 1.1 (`assets/fonts/OFL.txt`) | PASS — original license included |
| **Boost (`boost::regex`)** | Previously required by BornoTSF | **Removed** (replaced with zero-dependency C++23 implementation) | NOT APPLICABLE |

---

## 2. Compatibility Verification

The bundled Noto Sans Bengali variable TrueType font is redistributed under the SIL Open Font License 1.1. The unmodified license text is included at `assets/fonts/OFL.txt` and installed at `{app}\\licenses\\NotoSansBengali-OFL.txt`. Inno Setup registers it as a shared Windows font and deliberately leaves it installed on uninstall (`uninsneveruninstall`) so other programs that use it are not broken.

- Suborno IME contains no proprietary license incompatible with `GPL-3.0-or-later`.
- Every C++ source/header file derived from or integrated with BornoTSF carries the explicit SPDX header `// SPDX-License-Identifier: GPL-3.0-or-later` and preserves original author copyright notices.
- `LICENSE.md` in the repository root contains the full verbatim text of the GNU General Public License Version 3 (29 June 2007).
- The Inno Setup installer (`installer/windows/suborno_installer.iss`) sets `LicenseFile` to `LICENSE.md` and installs `LICENSE.md` alongside the binaries in `{app}` so every recipient receives the license terms and notice of source availability.

---

## 3. Distribution Obligations under GPL-3.0-or-later

When distributing binary releases (`Suborno-Setup-x64.exe`, `Suborno.exe`, `SubornoTSF.dll`):
1. Include the verbatim `LICENSE.md` (GNU GPL v3) in the installer wizard and installed application directory.
2. Preserve all copyright notices, modification notices, and `About` dialog attribution to Suborno IME, Jayed Ahsan Saad (BornoTSF), Muhammad Mominul Huque / Avro Team, and Khipro Team.
3. Provide the Complete Corresponding Source Code (including `CMakeLists.txt`, `src/`, `assets/`, `scripts/`, and `installer/windows/suborno_installer.iss`) alongside any binary distribution or via a written/hosted offer compliant with GPLv3 Section 6.
4. Never strip license headers or represent Suborno IME as proprietary software.


## 4. Bornomala Font Distribution Status

Suborno's own Candidate Window and On-Screen Keyboard can select the **Bornomala** family when it is already installed on Windows. The font binary is **not included** in the Suborno source tree or installer at this time. Codepotro's current font page provides an official download entry, but the available licensing metadata and the older Codepotro Fonts EULA are inconsistent about redistribution. Do not bundle, mirror, or install a copied Bornomala binary through Suborno until the copyright holder confirms the applicable redistribution terms in writing. Users may obtain and install Bornomala directly from the official Codepotro font page.

This restriction does not affect Suborno's GPL-3.0-or-later source license or the separately licensed Noto Sans Bengali asset.
