# Bangla Engine Layout Reference

The Windows build deliberately does **not** register a Suborno TSF input profile or keyboard category. Windows therefore keeps its existing input methods only (for example, **English (United States) — US keyboard**) and the `Win + Space` list does not gain a **Suborno IME** entry.

The five mappings below remain in the portable C++23 engine and are covered by engine tests. They are **not selectable system keyboards** in this build and do not convert keystrokes in Word, Notepad, browsers or other external applications. Global typing shortcuts and TSF candidate controls are not available while the Windows input profile is removed.

---

## 1. Borno Phonetic

- **Vowels**: `a` -> আ (`া`), `i` -> ই (`ি`), `I` -> ঈ (`ী`), `u` -> উ (`ু`), `U` -> ঊ (`ূ`), `e` -> এ (`ে`), `o` -> অ, `O` -> ও (`ো`), `OI` -> ঐ (`ৈ`), `OU` -> ঔ (`ৌ`), `rri` -> ঋ (`ৃ`).
- **Special Consonants & Signs**: `k`/`kh`/`g`/`gh`, `Ng` = ঙ, `NG` = ঞ, `ng` = ং, `T`/`Th`/`D`/`Dh`/`N`, `t`/`th`/`d`/`dh`/`n`, `R` = ড়, `Rh` = ঢ়, `S`/`sh` = শ, `Sh` = ষ, `TH`/`X`/`t`` ` = ৎ, `xx` = ঁ, `::` = ঃ.
- **Conjuncts & Reph**: `kkh` -> ক্ষ, `jNG` -> জ্ঞ, `rr` -> Reph (`র্`), e.g., `korrmo` -> কর্ম, `suborrNo` -> সুবর্ণ.
- **Escaping to English**: `\` after a token preserves literal backslash; `\\` outputs preceding text as literal ASCII (e.g., `english\\` -> `english`).
- **Auto-Correct**: Uses `assets/dictionaries/ac.json` (can be toggled in Settings or Candidate Window).

## 2. Avro Phonetic

- Full Avro phonetic rule set: `ami` -> আমি, `bangla` -> বাংলা, `amar sOnar bangla` -> আমার সোনার বাংলা, `brriShTi` -> বৃষ্টি, `kShoma` -> ক্ষমা, `shoNgkho` -> শঙ্খ, `onno` -> অন্ন.
- Uses `` ` `` (backtick) as join-breaker (`্` / vowel break).
- Digits convert `0..9` to `০..৯` (including decimal numbers like `0.8` -> `০.৮` and `3.14` -> `৩.১৪`).
- Auto-correct (`ac.json`) supported.

## 3. Khipro (`bn-khipro.mim`)

- Shift-less compositional Bangla layout driven by M17N state machine (`assets/layouts/bn-khipro.mim`).
- Common sequences:
  - Consonants: `k` -> ক, `kh` -> খ, `tf` -> ট, `tff` -> ঠ, `df` -> ড, `dff` -> ঢ, `nf` -> ণ, `sf` -> ষ, `sh` -> শ, `rf` -> ড়, `rff` -> ঢ়, `x` -> ং (`baxla` -> বাংলা).
  - Khondotta & Slicer: `t/` -> ৎ; `/` breaks conjuncts (`kkh` -> ক্ষ, `kkh/` -> কখ); `;` acts as separator (`k;kh` -> কখ).
  - Phola & Reph: `kr` -> ক্র, `kz` -> ক্য, `rz` -> র‍্য, `rrk` -> র্ক.
  - Explicit Hasanta: `qq` (`kqqnf` -> ক্ণ).

## 4. National (Jatiyo)

- Fixed keyboard layout with zero external regex dependencies.
- Supports both:
  - **Normal Mode**: Unicode logical order (`hfQVf` -> বাংলা, `jcf` -> কো).
  - **Traditional Mode**: Pre-base kar (`ি`, `ে`, `ৈ`) typed before consonant or multi-consonant cluster (`dj` -> কি, `cjf` -> কো, `djgNgm` -> ক্ষ্মি, `ckgvf` -> ত্রো).
- Post-cluster Reph (`A`) and phalas (`z` = `্র`, `Z` = `্য`) reorder automatically (`jmA` -> কর্ম, `jdz` -> ক্রি).

## 5. Probhat

- Fixed phonetic-inspired keymap supporting **Normal** (`baLla` -> বাংলা, `baMla` -> বাঙলা, `ki` -> কি, `k[a` -> কো) and **Traditional** (`ik` -> কি, `[k` -> কে, `ik/S/m` -> ক্ষ্মি) typing styles.
- Post-cluster Reph (`|`) reorders before the consonant cluster automatically.
