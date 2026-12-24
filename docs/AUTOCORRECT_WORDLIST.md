# Auto-correct word list (`autocorrect.tsv`) — provenance

## What this file is

`resources/dictionaries/autocorrect.tsv` is
**not** a Bangla dictionary. It is a phonetic respelling table consumed by
`AutoCorrectDictionary::ResolveAutoCorrect`:

- key = what the user typed (usually English spelling or Banglish),
- value = a respelling fed back into the Avro/Borno phonetic engines,
- identity entries (`key == value`, e.g. `:)`, `xD`) are a literal bypass:
  the typed text is inserted unchanged instead of being transliterated.

It is compiled at build time by `dictc` into `autocorrect.sbd`, which
the TSF DLL, the desktop Layout Editor and the on-screen keyboard
preview memory-map; CMake/installer stage it under
`assets/dictionaries/`. A per-user copy written by the Layout Editor
at `%APPDATA%\Suborno\dictionaries\autocorrect.sbd` wins over the
installed copy.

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

## TSV source, dictc and the sorted .sbd runtime (2026-12-24)

Flow: `resources/dictionaries/autocorrect.tsv` (source of truth, 386 rules,
`key<TAB>value[<TAB>weight[<TAB>flags]]`) -> `suborno_dictc`
(build-time compiler, `tools/dictc/`) -> `autocorrect.sbd` (sorted
16-byte records over a raw string pool, FNV-1a checksummed) ->
runtime memory-maps the image (`MappedFile`: `MapViewOfFile` on
Windows, `mmap` on POSIX) and answers exact lookup by binary search
over the records, comparing pool bytes in place -- no parse, no
copy, no decode, no per-lookup allocation. A prefix is one
contiguous range of the sorted records. dictc validates duplicates,
empty/overlong keys and values, printable UTF-8 (a UTF-8 BOM is
stripped, never part of the first key) and weight/flags; the
runtime TSV loader enforces the identical grammar and bounds, and round-trips its own
output through the runtime loader before writing; identical TSV
produces a byte-identical image. Every build regenerates the image
(`suborno_autocorrect_sbd` target) and the installer stages it as
`assets/dictionaries/autocorrect.sbd`.

The TSF runtime and OSK preview read only
`dictionaries/autocorrect.sbd`; there is no JSON/TSV parsing on the
keystroke path and `ac.json` no longer ships or is staged by the
installer. The Layout Editor alone still reads a legacy per-user
`ac.json` once, as migration, so custom rules from a pre-.sbd
install merge into the per-user `.sbd` instead of being lost;
saving removes the legacy file. One blocker remains outside the
code: `.github/workflows/windows-msvc.yml` still asserts the
installed `assets\dictionaries\ac.json`, and workflow files cannot
be pushed by the GitHub App, so that one assert line must be
changed to `autocorrect.sbd` by the user in the web UI before CI
can pass with `ac.json` deleted (paste-ready diff prepared). The
older `SUBAC001` double-array pack remains built/tested/benchmarked
for comparison but is not the shipped form: the deep format
benchmark showed sorted records beat it on load, lookup, prefix and
size.

Benchmark (`suborno_bench_autocorrect_dictionary`, Linux shared VM, noisy --
orders of magnitude only, not a Windows/PC claim; .sbd load here is
the in-memory copy path, the shipped path additionally skips the
copy by mapping the file):

| Format | Bytes | Load | Lookup | Prefix(3) |
|---|---:|---:|---:|---:|
| ac.json (386, historical, removed) | 8,419 | ~114 µs | ~61 ns | ~239 ns |
| autocorrect.tsv (386) | 5,326 | ~97 µs | ~60 ns | ~236 ns |
| ac pack SUBAC001 (386) | 27,039 | ~60 µs | ~152 ns | ~1,104 ns |
| ac.sbd sorted (386) | 10,802 | ~28 µs | ~98 ns | ~267 ns |
| lexicon TSV (34,284 keys) | 1,065,109 | ~23.9 ms | ~109 ns | ~1,530 ns |
| lexicon pack (34,284 keys) | 2,271,503 | ~5.0 ms | ~531 ns | ~13,637 ns |
| lexicon .sbd (34,284 keys) | 1,545,157 | ~3.9 ms | ~438 ns | ~1,813 ns |

Honest limits: at 386 rules the hash map still wins exact lookup
(~60 ns vs ~98 ns); the .sbd wins load and needs no parse or
per-entry allocation in any host process, which is the property
that matters inside every app the DLL loads into, and it scales to
the lexicon size without the pack's decode cost. "Rocket speed" on
the user's PC is not claimed until measured there.
