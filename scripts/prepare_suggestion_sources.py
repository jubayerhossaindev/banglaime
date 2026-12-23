#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
"""Prepare licence-filtered suggestion sources for build_suggestion_data.py.

Downloads nothing. The caller supplies the two verified archives/files:

  --aksharantar ben.zip
      AI4Bharat Aksharantar Bengali split. Only the manually collected
      rows enter training (AK-Freq from train, CC BY) plus Wikidata
      rows; Dakshina (CC BY-SA), Samanantar (CC BY-NC card), IndicCorp
      and "Existing" mined rows are excluded (docs/ENGINE_SUGGESTION.md).
      The AK-* rows of the test split become the held-out pair set and
      are never trained on.
  --banglatlit-train BanglaTLit_train.csv
      BanglaTLit (MIT). Word pairs are aggregated only from sentences
      whose Roman and Bangla token counts match, and only pairs seen
      at least twice; raw sentences are never shipped. The Bangla
      sentences become the next-word corpus (aggregated counts only).
  --banglatlit-test BanglaTLiT_test.csv
      Held-out sentences for next-word evaluation (sampled).

Outputs in --out-dir: pairs.tsv, corpus.txt, heldout_pairs.tsv,
heldout_nextword.txt and provenance.json (records for pairs.tsv and
corpus.txt naming the original sources, licences and SHA-256 of the
supplied files). Deterministic for identical inputs.
"""

import argparse
import collections
import csv
import hashlib
import json
import pathlib
import re
import sys
import unicodedata
import zipfile

ROMAN_RE = re.compile(r"^[a-z'-]{2,64}$")
BANGLA_TOKEN_RE = re.compile(r"[\u0980-\u09ff\u200c\u200d]+")
ROMAN_TOKEN_RE = re.compile(r"[A-Za-z][A-Za-z'-]*")

AKSHARANTAR_URL = "https://huggingface.co/datasets/ai4bharat/Aksharantar"
BANGLATLIT_URL = "https://github.com/farhanishmam/BanglaTLit"


def normalize_bangla(word: str) -> str:
    word = unicodedata.normalize("NFC", word.strip())
    return (
        word.replace("\u09df", "\u09af\u09bc")
        .replace("\u09dc", "\u09a1\u09bc")
        .replace("\u09dd", "\u09a2\u09bc")
    )


def valid_bangla(word: str) -> bool:
    return bool(word) and all(
        "\u0980" <= ch <= "\u09ff" or ch in "\u200c\u200d" for ch in word
    )


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def aksharantar_pairs(archive: pathlib.Path):
    """(train pairs, held-out pairs) after the licence source filter."""
    train: collections.Counter = collections.Counter()
    heldout: collections.Counter = collections.Counter()
    with zipfile.ZipFile(archive) as bundle:
        with bundle.open("ben_train.json") as handle:
            for line in handle:
                row = json.loads(line)
                source = row.get("source")
                if source not in ("AK-Freq", "Wikidata"):
                    continue
                roman = str(row.get("english word", "")).strip().lower()
                bangla = normalize_bangla(str(row.get("native word", "")))
                if ROMAN_RE.match(roman) and valid_bangla(bangla):
                    # Manually collected frequent words outweigh mined
                    # Wikidata name transliterations in ranking.
                    train[(roman, bangla)] += 100 if source == "AK-Freq" else 10
        with bundle.open("ben_test.json") as handle:
            for line in handle:
                row = json.loads(line)
                if not str(row.get("source", "")).startswith("AK-"):
                    continue
                roman = str(row.get("english word", "")).strip().lower()
                bangla = normalize_bangla(str(row.get("native word", "")))
                if ROMAN_RE.match(roman) and valid_bangla(bangla):
                    heldout[(roman, bangla)] += 1
    return train, heldout


def banglatlit(train_csv: pathlib.Path, test_csv: pathlib.Path):
    """(aggregated word pairs, Bangla corpus lines, held-out sentences)."""
    pairs: collections.Counter = collections.Counter()
    corpus: list[str] = []
    with train_csv.open(encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            roman_tokens = ROMAN_TOKEN_RE.findall(row.get("text_transliterated") or "")
            bangla_tokens = [
                normalize_bangla(token)
                for token in BANGLA_TOKEN_RE.findall(row.get("text_bengali") or "")
            ]
            bangla_tokens = [t for t in bangla_tokens if valid_bangla(t)]
            if len(bangla_tokens) >= 2:
                corpus.append(" ".join(bangla_tokens))
            if roman_tokens and len(roman_tokens) == len(bangla_tokens):
                for roman, bangla in zip(roman_tokens, bangla_tokens):
                    roman = roman.lower()
                    if ROMAN_RE.match(roman):
                        pairs[(roman, bangla)] += 1
    # Casual spellings seen once are mostly alignment noise.
    pairs = collections.Counter(
        {pair: count * 5 for pair, count in pairs.items() if count >= 2}
    )
    heldout: list[str] = []
    with test_csv.open(encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            tokens = [
                normalize_bangla(token)
                for token in BANGLA_TOKEN_RE.findall(row.get("text_bengali") or "")
            ]
            tokens = [t for t in tokens if valid_bangla(t)]
            if len(tokens) >= 3:
                heldout.append(" ".join(tokens))
    return pairs, corpus, heldout[:2000]


def write_pairs(path: pathlib.Path, pairs: collections.Counter) -> None:
    lines = [
        f"{roman}\t{bangla}\t{count}\n"
        for (roman, bangla), count in sorted(pairs.items())
    ]
    path.write_text("".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--aksharantar", required=True, type=pathlib.Path)
    parser.add_argument("--banglatlit-train", required=True, type=pathlib.Path)
    parser.add_argument("--banglatlit-test", required=True, type=pathlib.Path)
    parser.add_argument("--out-dir", required=True, type=pathlib.Path)
    args = parser.parse_args()

    train, heldout = aksharantar_pairs(args.aksharantar)
    casual, corpus, heldout_sentences = banglatlit(
        args.banglatlit_train, args.banglatlit_test
    )
    pairs = train + casual
    # A held-out pair that also occurs in training is not held out.
    heldout = collections.Counter(
        {pair: count for pair, count in heldout.items() if pair not in pairs}
    )

    args.out_dir.mkdir(parents=True, exist_ok=True)
    write_pairs(args.out_dir / "pairs.tsv", pairs)
    write_pairs(args.out_dir / "heldout_pairs.tsv", heldout)
    (args.out_dir / "corpus.txt").write_text(
        "\n".join(corpus) + "\n", encoding="utf-8"
    )
    (args.out_dir / "heldout_nextword.txt").write_text(
        "\n".join(heldout_sentences) + "\n", encoding="utf-8"
    )
    provenance = [
        {
            "source": "AI4Bharat Aksharantar ben (AK-Freq CC BY rows + "
            "Wikidata rows only) and BanglaTLit aggregated word pairs",
            "url": AKSHARANTAR_URL,
            "license": "CC BY 4.0 (Aksharantar manual part); MIT (BanglaTLit)",
            "sha256": sha256(args.out_dir / "pairs.tsv"),
            "file": "pairs.tsv",
            "upstream_sha256": {
                "ben.zip": sha256(args.aksharantar),
                "BanglaTLit_train.csv": sha256(args.banglatlit_train),
            },
        },
        {
            "source": "BanglaTLit Bangla sentences (aggregated counts only)",
            "url": BANGLATLIT_URL,
            "license": "MIT",
            "sha256": sha256(args.out_dir / "corpus.txt"),
            "file": "corpus.txt",
            "upstream_sha256": {
                "BanglaTLit_train.csv": sha256(args.banglatlit_train),
            },
        },
    ]
    (args.out_dir / "provenance.json").write_text(
        json.dumps(provenance, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    print(
        f"pairs={len(pairs)} heldout_pairs={len(heldout)} "
        f"corpus_lines={len(corpus)} heldout_sentences={len(heldout_sentences)}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
