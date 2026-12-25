<!-- SPDX-FileCopyrightText: 2026 Suborno IME Authors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Dictionary: TSV source, dictc, sorted .sbd runtime

## Canonical implementation (2026-12-24)

Two implementations were built in parallel. The canonical one is
`feat/tsv-dictc-sorted-sbd` (this branch): `autocorrect.tsv` source ->
`tools/dictc` -> sorted `.sbd` integrated into
`AutoCorrectDictionary`, memory-mapped by TSF/OSK/Layout Editor,
staged by CMake + installer, covered by unit differential tests
and the desktop E2E custom-rule leg.

The parallel `banglaime-sbd` checkout (base `69ad52d`, uncommitted)
holds a separate `SortedDictionary` view (magic `SUBSBD01`, 20-byte
records, pool deduplication, weight-ranked prefix, `TopCandidates`).
It is **preserved untouched**, not deleted and not merged: its base
is newer, but it is not integrated with the Layout Editor,
installer staging or E2E, and adopting it would mean two runtime
dictionary types. Salvage candidates for a later, separately
benchmarked step: weight-ranked prefix order, a `TopCandidates`
API, and pool deduplication. Ranking today is the documented
length-then-lexicographic order in both TSV and .sbd forms, so the
differential is exact; changing ranking is a product decision, not
a format detail.

This branch's base (`7085bd3`) predates the flaky-activation fix
(`69ad52d`); integration must rebase/merge onto that line first.
Nothing here is merged or released without explicit approval.

## Contract

- Source of truth: `resources/dictionaries/autocorrect.tsv`, 386 rules,
  `key<TAB>value[<TAB>weight 0-1000[<TAB>flags]]`, `#` comments,
  CRLF tolerated, UTF-8 BOM stripped.
- `dictc` (C++23, build time) validates: duplicate keys (build
  error), key 1-64 bytes, value 1-65535 bytes, printable UTF-8,
  weight, `literal`/`0` flags. It round-trips its own output
  through the runtime loader before writing. Identical TSV gives a
  byte-identical image.
- `.sbd` image: 64-byte header (magic `SBDT0001`, version,
  entry count, records/pool offsets, pool size), 16-byte records
  sorted by key (key/value offset+length, quantized weight, flags,
  reserved), raw string pool, FNV-1a checksum trailer.
- Runtime: memory-mapped (`MapViewOfFile` Windows, `mmap` POSIX),
  whole-image validation once at load (magic, version, section
  arithmetic, checksum, record bounds, strict key order, non-empty
  values, known flag bits, zero reserved), then exact lookup by
  binary search and prefix by contiguous range. No JSON/TSV
  parsing, no copy, no per-lookup allocation except the returned
  string. A corrupt image is refused whole; the last valid
  dictionary survives.
- Duplicates: dictc refuses them in the shipped source; the TSV
  loader and `BuildSbd` keep the last occurrence (user-merged
  tables), stable and differentially tested.
- `ac.json` does not ship. The Layout Editor reads a legacy
  per-user `ac.json` once as migration so custom rules survive;
  saving writes the per-user `.sbd` and removes the legacy file.

## Remaining blockers (not code)

1. `.github/workflows/windows-msvc.yml` asserts installed
   `assets\dictionaries\ac.json`; workflow files cannot be pushed
   by the GitHub App. The user must change that one line to
   `assets\dictionaries\autocorrect.sbd` in the GitHub web UI
   (paste-ready file/diff prepared) before CI can go green with
   `ac.json` deleted.
2. Push/CI/merge need fresh explicit approval (push stop in
   force, `gh` logged out).
3. Windows/PC proof: install on the user's PC, type, custom rule
   via Layout Editor, uninstall removes the `.sbd`. Linux numbers
   are never PC proof.

## .sbd identification and Windows file association

`.sbd` alone identifies nothing: the extension is also used by
Thunderbird mail subfolders (directories), DNASTAR SeqBuilder,
Superbase data definitions and the discontinued Microsoft Office
Accounting. So the runtime identifies a Suborno dictionary by its
`SBDT0001` magic header, then validates version, section
arithmetic and FNV-1a checksum before any lookup; a renamed image
loads, a foreign or corrupt `.sbd` is refused whole. Extension is
never trusted.

The installer registers ProgId `Suborno.BinaryDictionary`
(friendly name "Suborno Binary Dictionary", Suborno icon) so
Explorer shows a name and icon instead of an unknown blank type.
Because the extension is shared, the ProgId is always registered
(it only adds an "Open with" choice) but the `.sbd` default is
claimed only when unclaimed or already ours, and never over a
per-user UserChoice owned by another program. Double-click runs
`Suborno.exe --verify-dictionary "%1"`: it verifies by
magic/version/checksum and shows rule count and guidance; it
never executes or edits the dictionary. Uninstall removes the
ProgId and removes the `.sbd` default only while it still points
at `Suborno.BinaryDictionary`, preserving any later choice.
Decision logic is locally tested by
`scripts/windows/test_sbd_association.ps1` (pure logic + installer
mirror check); the real Explorer/registry behaviour still needs
Windows CI/PC proof.
