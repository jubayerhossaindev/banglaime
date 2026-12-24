# Auto-correct word list (`ac.json`) — provenance

## What this file is

`resources/dictionaries/ac.json` is
**not** a Bangla dictionary. It is a phonetic respelling table consumed by
`AutoCorrectDictionary::ResolveAutoCorrect`:

- key = what the user typed (usually English spelling or Banglish),
- value = a respelling fed back into the Avro/Borno phonetic engines,
- identity entries (`key == value`, e.g. `:)`, `xD`) are a literal bypass:
  the typed text is inserted unchanged instead of being transliterated.

It is loaded by the TSF DLL, the desktop Layout Editor and the on-screen
keyboard preview, staged by CMake/installer under `assets/dictionaries/`,
and overridable per user from `%APPDATA%\Suborno\dictionaries\ac.json`.

## Provenance of the current list

The previous 1,810-entry list had **unverified provenance**: no source or
license note in the file, and project docs only claimed a
"BornoTSF / Avro community" origin. That blocked any claim of full
ownership of the shipped data.

The current 386-entry list was authored from scratch for Suborno:

1. Entries were written from general Bangla/English usage knowledge —
   common emoticons, English loanwords typed in English spelling
   (`computer`, `internet`, `wifi`, …), place names, and frequent Bangla
   words whose English/Banglish spelling transliterates wrongly
   (`dhaka` → ঢাকা, `shundor` → সুন্দর, …). No third-party dictionary,
   word list, or language model was copied or consulted for the entries;
   in particular nothing comes from Saadestion (CC BY-NC).
2. Every entry was then verified mechanically against both phonetic
   engines: the respelling value must convert to the intended Bangla
   word. 376 of 386 entries convert exactly in both Avro and Borno
   Phonetic; the remaining 10 are exact in one engine only (Avro-only
   `Z`/`^` spellings such as অ্যাপ/চাঁদ, and one Borno-only case), which
   is still strictly better than the uncorrected output. Entries whose
   naive transliteration was already correct were dropped.
3. Functional overlap with the old list is expected and unavoidable
   (e.g. `wifi` can only respell one way); measured after authoring,
   153 of 386 keys also existed in the old list and 84 key→value pairs
   are identical. The selection, however, is original.

## Known trade-off

The old list covered many more obscure Bangla word forms. Measured
differentially over the old list's 1,810 keys, only ~7% produce the same
final output with the new list — the rest fall back to plain phonetic
transliteration (usually readable, sometimes misspelled). This is the
deliberate price of a list the project actually owns. Grow it from
first-party sources only:

- user corrections collected via the Layout Editor (with consent),
- frequency analysis of the project's own Bangla texts/docs,
- hand-authored additions following the verification step above.

Do not bulk-import any external dictionary or word list without a
recorded license that permits redistribution under GPL-3.0-or-later.

## TSV source and binary pack (2026-12-24)

`resources/dictionaries/ac.tsv` (`key<TAB>value`, sorted) is now the
source-of-truth text form of the same 386 rules; a unit test pins it
identical to `ac.json`. `AutoCorrectDictionary` loads `.tsv` directly
and also the runtime binary form `SUBAC001`: a double-array trie over
rule keys plus a front-coded string pool, FNV-1a checksummed, built by
`AutoCorrectDictionary::BuildPack`. The suggestion lexicon already
ships the same design as `SUBDAT1`; this is its auto-correct twin.

Benchmark (`suborno_bench_ac_dictionary`, Linux shared VM, noisy —
treat as orders of magnitude, reproduce before quoting):

| Format | Bytes | Load | Lookup | Prefix(3) |
|---|---:|---:|---:|---:|
| ac.json (386) | 8,419 | ~0.1–0.9 ms | ~60–470 ns | ~0.2–3.6 µs |
| ac.tsv (386) | 5,326 | ~0.09–0.5 ms | ~60–410 ns | ~0.2–3.5 µs |
| ac pack (386) | 27,039 | ~0.06–0.47 ms | ~100–910 ns | ~0.6–20 µs |
| lexicon TSV (34,284 keys) | 1,065,109 | ~33–101 ms | ~110–690 ns | ~1.3–7.5 µs |
| lexicon pack (34,284 keys) | 2,271,503 | ~9–23 ms | ~400–1,540 ns | ~5.6–20 µs |

Honest conclusion: the pack wins **load time** at scale (no parse, no
per-entry allocation) and loses **lookup/prefix** to the in-memory hash
map + sorted key index, and it is larger on disk. For 386 rules that
trade is not yet worth switching the shipped runtime path; the pack
becomes the right default when the rule list grows into the tens of
thousands, or after the pool decode is made allocation-free. Until
then `ac.json` stays the shipped file, `ac.tsv` is the editable
source, and the pack is built/tested/benchmarked but not yet staged
by the installer. Next steps: build-time pack generation + installer
staging, Layout Editor writing TSV, user-override migration, then
delete `ac.json`.
