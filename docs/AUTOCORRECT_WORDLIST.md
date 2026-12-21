# Auto-correct word list (`ac.json`) — provenance

## What this file is

`resources/dictionaries/ac.json` (and the legacy duplicate
`resources/entries/ac.json`, kept byte-identical until it can be removed) is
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
