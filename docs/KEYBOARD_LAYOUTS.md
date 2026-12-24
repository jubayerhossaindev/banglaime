# Keyboard Layouts & Shortcuts

Suborno IME supports five Bangla keyboard layouts with a unified global toggle shortcut (`Ctrl+Alt+B`).

Select the active layout from the Suborno Top Bar. When the Top Bar is hidden, right-click the Suborno tray icon and choose a layout from **Keyboard Layout**. All five layouts run on Suborno's single TSF profile (`...E501`) under the Bangla (Bangladesh) TSF language (`0x0845`); the chosen layout is stored as `CurrentLayout` under `HKCU\Software\Suborno`. You do not need to use `Win + Space` to switch between Suborno layouts. The Windows language bar / input indicator is **Hidden by default** (`HKCU\Software\Microsoft\CTF\LangBar` `ShowStatus=3`), so no extra `ENG` indicator competes with the Suborno Top Bar. The previous Windows language-bar value is saved and restored on uninstall; the indicator can be brought back any time from Suborno Settings or Windows Settings > Time & language > Typing > Advanced keyboard settings > Language bar options. If Windows per-app input ("Let me use a different input method for each app window") is enabled, a newly focused app would otherwise start on the default input method; when Bangla mode is on, Suborno activates its single profile in the app that comes to the foreground, with the layout taken from the registry, so Bangla typing follows the user without re-selecting a layout per app.

## Global Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl + Alt + B` | Toggle Bangla typing vs. English passthrough (commits active composition safely) |
| `Up` / `Down` / `Tab` | Navigate candidate popup (when multiple candidates are visible) |
| `Space` / `Enter` | Commit selected candidate and insert space/newline |
| `Esc` / `Ctrl + Backspace` | Cancel active composition buffer |

---

## 1. Borno Phonetic

- **Vowels**: `a` -> আ (`া`), `i` -> ই (`ি`), `I` -> ঈ (`ী`), `u` -> উ (`ু`), `U` -> ঊ (`ূ`), `e` -> এ (`ে`), `o` -> অ, `O` -> ও (`ো`), `OI` -> ঐ (`ৈ`), `OU` -> ঔ (`ৌ`), `rri` -> ঋ (`ৃ`).
- **Special Consonants & Signs**: `k`/`kh`/`g`/`gh`, `Ng` = ঙ, `NG` = ঞ, `ng` = ং, `T`/`Th`/`D`/`Dh`/`N`, `t`/`th`/`d`/`dh`/`n`, `R` = ড়, `Rh` = ঢ়, `S`/`sh` = শ, `Sh` = ষ, `TH`/`X`/`t`` ` = ৎ, `xx` = ঁ, `::` = ঃ.
- **Conjuncts & Reph**: `kkh` -> ক্ষ, `jNG` -> জ্ঞ, `rr` -> Reph (`র্`), e.g., `korrmo` -> কর্ম, `suborrNo` -> সুবর্ণ.
- **Escaping to English**: `\` after a token preserves literal backslash; `\\` outputs preceding text as literal ASCII (e.g., `english\\` -> `english`).
- **Auto-Correct**: Source `resources/dictionaries/autocorrect.tsv` (386 rules) is compiled by dictc to `autocorrect.sbd` (can be toggled in Settings or Candidate Window); the installer stages the `.sbd` under the runtime `assets/` directory.

## 2. Avro Phonetic

- Full Avro phonetic rule set: `ami` -> আমি, `bangla` -> বাংলা, `amar sOnar bangla` -> আমার সোনার বাংলা, `brriShTi` -> বৃষ্টি, `kShoma` -> ক্ষমা, `shoNgkho` -> শঙ্খ, `onno` -> অন্ন.
- Uses `` ` `` (backtick) as join-breaker (`্` / vowel break).
- Digits convert `0..9` to `০..৯` (including decimal numbers like `0.8` -> `০.৮` and `3.14` -> `৩.১৪`).
- Auto-correct (`autocorrect.tsv` → `autocorrect.sbd`) supported.

## 3. Khipro (`bn-khipro.mim`)

- Shift-less compositional Bangla layout driven by M17N state machine (`resources/layouts/bn-khipro.mim`, staged under runtime `assets/`).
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
