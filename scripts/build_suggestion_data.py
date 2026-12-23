#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
"""Build Suborno suggestion data from licence-verified sources.

Inputs are deliberately explicit; this tool downloads nothing and bundles
no word list of its own:

  --pairs FILE     TSV: roman<TAB>bangla[<TAB>count]
  --corpus FILE    UTF-8 Bangla text, one sentence per line (optional,
                   repeatable). Supplies word frequency and next-word
                   bigram/trigram counts.
  --provenance FILE
                   JSON list of {"source", "url", "license", "sha256"}
                   records, one per input file. The build refuses to run
                   without it, so no entry of unknown origin can enter
                   the shipped model.
  --out-dir DIR    Receives lexicon.tsv, nextword.tsv and
                   provenance.json (copied verbatim).

Output is deterministic: identical inputs produce byte-identical files.
Only pairs whose Bangla word is a single token are kept; frequencies
come from the pair count plus corpus occurrences.
"""

import argparse
import collections
import hashlib
import json
import pathlib
import re
import sys
import unicodedata

ROMAN_RE = re.compile(r"^[a-z'-]{1,64}$")
TOKEN_RE = re.compile(r"[^\s।॥,;:!?()\[\]{}\"'“”‘’]+")
MAX_LEXICON = 2_000_000
MAX_NEXTWORD_ROWS = 4_000_000


def normalize_bangla(word: str) -> str:
    word = unicodedata.normalize("NFC", word.strip())
    # NFC already decomposes য়/ড়/ঢ়; keep the explicit mapping so the
    # output matches the engine's NormalizeNuktaFormsUtf8 exactly.
    return (
        word.replace("\u09df", "\u09af\u09bc")
        .replace("\u09dc", "\u09a1\u09bc")
        .replace("\u09dd", "\u09a2\u09bc")
    )


def valid_word(word: str) -> bool:
    # ZWJ/ZWNJ are format characters (category Cf) but legitimate inside
    # Bangla words; every other control/format character is rejected.
    return bool(word) and len(word) <= 256 and not any(
        (unicodedata.category(ch).startswith("C") and ch not in "\u200c\u200d")
        or ch.isspace()
        for ch in word
    )


def read_pairs(path: pathlib.Path) -> dict[tuple[str, str], int]:
    pairs: dict[tuple[str, str], int] = collections.Counter()
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) not in (2, 3):
            raise SystemExit(f"{path}:{number}: expected roman<TAB>bangla[<TAB>count]")
        roman = fields[0].strip().lower()
        bangla = normalize_bangla(fields[1])
        if not ROMAN_RE.match(roman) or not valid_word(bangla):
            raise SystemExit(f"{path}:{number}: invalid pair {fields!r}")
        count = 1
        if len(fields) == 3:
            if not fields[2].isdigit() or int(fields[2]) == 0:
                raise SystemExit(f"{path}:{number}: count must be a positive integer")
            count = int(fields[2])
        pairs[(roman, bangla)] += count
    if len(pairs) > MAX_LEXICON:
        raise SystemExit(f"lexicon would exceed {MAX_LEXICON} entries")
    return pairs


def read_corpus(paths: list[pathlib.Path]):
    unigrams: collections.Counter[str] = collections.Counter()
    bigrams: collections.Counter[tuple[str, str]] = collections.Counter()
    trigrams: collections.Counter[tuple[str, str, str]] = collections.Counter()
    for path in paths:
        for line in path.read_text(encoding="utf-8").splitlines():
            for sentence in re.split(r"[।॥.!?]+", line):
                tokens = [normalize_bangla(t) for t in TOKEN_RE.findall(sentence)]
                tokens = [t for t in tokens if valid_word(t)]
                unigrams.update(tokens)
                bigrams.update(zip(tokens, tokens[1:]))
                trigrams.update(zip(tokens, tokens[1:], tokens[2:]))
    return unigrams, bigrams, trigrams


def check_provenance(path: pathlib.Path, inputs: list[pathlib.Path]) -> list[dict]:
    records = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(records, list) or not records:
        raise SystemExit("provenance must be a non-empty JSON list")
    by_name = {}
    for record in records:
        for key in ("source", "url", "license", "sha256", "file"):
            if not record.get(key):
                raise SystemExit(f"provenance record missing {key!r}: {record!r}")
        by_name[record["file"]] = record
    for input_path in inputs:
        record = by_name.get(input_path.name)
        if record is None:
            raise SystemExit(f"no provenance record for input file {input_path.name}")
        digest = hashlib.sha256(input_path.read_bytes()).hexdigest()
        if digest != record["sha256"].lower():
            raise SystemExit(
                f"sha256 mismatch for {input_path.name}: file {digest}, "
                f"provenance {record['sha256']}"
            )
    return records


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pairs", required=True, type=pathlib.Path)
    parser.add_argument("--corpus", action="append", default=[], type=pathlib.Path)
    parser.add_argument("--provenance", required=True, type=pathlib.Path)
    parser.add_argument("--out-dir", required=True, type=pathlib.Path)
    parser.add_argument("--min-nextword-count", type=int, default=2)
    args = parser.parse_args()

    records = check_provenance(args.provenance, [args.pairs, *args.corpus])
    pairs = read_pairs(args.pairs)
    unigrams, bigrams, trigrams = read_corpus(args.corpus)

    args.out_dir.mkdir(parents=True, exist_ok=True)

    lexicon_lines = []
    for (roman, bangla), count in pairs.items():
        frequency = count + unigrams.get(bangla, 0)
        lexicon_lines.append((roman, bangla, frequency))
    lexicon_lines.sort(key=lambda row: (row[0], row[1]))
    (args.out_dir / "lexicon.tsv").write_text(
        "".join(f"{roman}\t{bangla}\t{frequency}\n" for roman, bangla, frequency in lexicon_lines),
        encoding="utf-8",
    )

    next_rows = []
    for (previous, following), count in bigrams.items():
        if count >= args.min_nextword_count:
            next_rows.append((previous, following, count))
    trigram_rows = []
    for (first, second, following), count in trigrams.items():
        if count >= args.min_nextword_count:
            trigram_rows.append((first, second, following, count))
    if len(next_rows) + len(trigram_rows) > MAX_NEXTWORD_ROWS:
        raise SystemExit(f"next-word table would exceed {MAX_NEXTWORD_ROWS} rows")
    next_rows.sort()
    trigram_rows.sort()
    (args.out_dir / "nextword.tsv").write_text(
        "".join(f"{a}\t{b}\t{count}\n" for a, b, count in next_rows)
        + "".join(f"{a}\t{b}\t{c}\t{count}\n" for a, b, c, count in trigram_rows),
        encoding="utf-8",
    )

    (args.out_dir / "provenance.json").write_text(
        json.dumps(records, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    print(
        f"lexicon={len(lexicon_lines)} bigrams={len(next_rows)} "
        f"trigrams={len(trigram_rows)}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
