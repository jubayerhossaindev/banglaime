# Engine suggestion layer: trie, smart correction, next-word, WFST

Status: **wired into the typing path** behind the
`suggestionCandidates` setting (default on, registry
`SuggestionCandidates`). The shipped lexicon is built from the
licence-verified sources below; held-out numbers are measured, not
claimed. Suggestions rank below the learnt choice and the rule
conversion, so the primary conversion and commit-on-space behaviour
are unchanged (false-correction rate 0 on the held-out set).

## Why

The rule-based engines convert one Roman spelling to one Bangla word.
They cannot rank alternatives, complete a half-typed word, correct a
typo, or predict the next word beyond a handful of hand-written
bigrams. The suggestion layer adds those abilities on top, without
touching the verified conversion rules:

| Piece | Code | What it does |
|---|---|---|
| Lexicon trie | `SuggestionEngine::Complete` | Prefix completion over Roman keys, frequency-ranked, best-first traversal with subtree-score pruning |
| Smart correction | `SuggestionEngine::Correct` | Exact match, one-edit neighbours (delete / transpose / substitute / insert) and Roman spelling equivalences (`ph`/`f`, `sh`/`s`, `oo`/`u`, …), ranked by frequency minus edit cost |
| Next-word | `SuggestionEngine::PredictNext` | Bigram and trigram counts, trigram first with bigram backoff |
| WFST runtime | `WeightedTransducer` | Non-negative weighted arcs (single- or multi-character input labels, epsilon arcs), Dijkstra n-best decode with expansion caps |
| Joint-sequence model | `JointSequenceModel` | Clean-room WFST transliteration trained from Roman/Bangla pairs (below) |

Everything is native C++23 with zero runtime dependency: no OpenFST,
no Marisa Trie, no model file format owned by anyone else.

## Clean-room boundary

The joint-sequence method (align word pairs into joint
Roman-chunk/Bangla-cluster units, estimate an n-gram model over the
units, compile to a WFST, decode n-best) is a published research
technique. This implementation — alignment costs, smoothing choice,
state layout, file formats, tests — was written for Suborno from that
general method. In particular:

- Saadestion is CC BY-NC 4.0. Its code, model, and data are **not**
  copied, ported, or used for training. Non-commercial terms cannot
  be combined with GPL-3.0 distribution.
- Borno/Bijoy dictionaries and language models are closed and are not
  used.
- The old `ac.json` of unknown provenance is not used as training
  data. The hand-written replacement (PR #50) may seed the lexicon.

## How the WFST model works

1. **Alignment.** Each training pair is aligned by minimum-cost
   dynamic programming: Roman chunks of 1–3 characters emit at most
   one Bangla grapheme cluster (or nothing, for silent letters), and a
   cluster may be emitted with no Roman input. Costs come from a
   hand-written romanisation prior (e.g. `kh` → খ is cheap, an
   unrelated consonant is expensive).
2. **Estimation.** Joint units form sequences padded with BOS/EOS.
   Bigram counts are smoothed with Witten-Bell: seen successors share
   `count / (total + distinct)`, and the remaining
   `distinct / (total + distinct)` mass becomes an epsilon backoff arc
   to a unigram state.
3. **Compilation.** One state per joint unit (the context after
   emitting it), plus BOS and backoff states. Arcs consume a Roman
   chunk, emit a Bangla cluster, and weigh `-log P`. EOS probability
   becomes the final weight.
4. **Decoding.** Dijkstra n-best search over (input position, state),
   arcs indexed by first input byte, with visit and expansion caps so
   a pathological model cannot stall a keystroke. Unseen combinations
   of seen chunks decode through backoff.

## Data: verified free sources

The engine ships no word list of its own; data is built offline by
`scripts/build_suggestion_data.py`, which refuses to run without a
provenance record (source, URL, licence, SHA-256) for every input.
Candidate sources, verified 2026-12-22:

| Source | Content | Licence | Use |
|---|---|---|---|
| AI4Bharat Aksharantar (`ben`) | ~1.23M Roman↔Bangla pairs (train split) | CC BY (manual part), CC0 packaging (mined part) | **Primary training pairs, source-filtered:** manual rows (AK-Freq/AK-NEI/AK-NEF/Ak-Uni) and Wikidata rows only. Dakshina rows are CC BY-SA, Samanantar rows carry a CC BY-NC card, and "existing sources" are mixed — all excluded |
| BanglaTLit | 42,705 romanised chat sentence pairs | MIT (repository) | Casual spelling variants as aggregated word-pair counts only; raw sentences are not shipped (upstream comment provenance and PII) |
| LibreOffice hunspell `bn_BD` | Bangla spelling dictionary with affix rules | GPL-2.0-or-later | Bangla word inventory and spelling validation (no Roman keys, no frequency) |
| Bengali Wikipedia dump | ~190k articles | CC BY-SA 4.0 | Own unigram/bigram/trigram counts for frequency and next-word; derived tables stay in a separate directory under their own CC BY-SA 4.0 marking |
| Google Dakshina | 25k train / 2.5k dev / 2.5k test Bangla lexicon, 10k romanised sentences | CC BY-SA 4.0 | **Evaluation only** (held-out benchmark), never training |
| FrequencyWords `bn_50k` | 50k words with occurrence counts | CC BY-SA 4.0 | Spoken-language frequency cross-check |
| Tatoeba (Bangla) | Sentences | CC BY 2.0 FR | Small next-word corpus supplement |

Excluded after verification: B-CORE (dataset card claims CC BY 4.0
but its paper restricts it to non-commercial research and it contains
CC BY-NC material) and the Obadh lexicon (dataset repository has no
licence file; sources include a private book collection and news text
of unrecorded licence). Neither may be copied into shipped data.

Rules: every shipped table carries its provenance file; attribution
for CC BY material goes in `LICENSES/THIRD_PARTY_NOTICES.md`; a source
whose licence cannot be verified at its primary location does not
enter the build. CC BY-SA-derived tables live in their own directory
with their own licence marking, so the C++ code stays
GPL-3.0-or-later and commercial distribution remains possible under
either licence with attribution and notices preserved.

Build example:

```text
python scripts/build_suggestion_data.py \
  --pairs pairs.tsv --corpus corpus.txt \
  --provenance provenance.json --out-dir resources/suggestion
```

Outputs `lexicon.tsv` (`roman<TAB>bangla<TAB>frequency`),
`nextword.tsv` (bigram/trigram counts), and `provenance.json`.
Identical inputs produce byte-identical outputs.

## Shipped data

Built by `scripts/prepare_suggestion_sources.py` (licence source
filter) followed by `scripts/build_suggestion_data.py`; provenance
with upstream SHA-256 in `resources/suggestion/provenance.json`:

- `lexicon.tsv`: 38,657 entries (34,284 Roman keys, 31,544 Bangla
  forms) from Aksharantar AK-Freq (CC BY) + Wikidata rows and
  BanglaTLit (MIT) aggregated word pairs seen at least twice.
  Dakshina, Samanantar, IndicCorp and "Existing" rows are excluded.
- `nextword.tsv`: 20,886 bigram + 6,839 trigram rows (count >= 3)
  aggregated from BanglaTLit Bangla sentences; raw sentences are
  never shipped.
- Held-out sets (never trained on): `tests/data/suggestion_heldout.tsv`
  (4,855 Aksharantar test AK-* pairs) and
  `tests/data/nextword_heldout.txt` (2,000 BanglaTLit test sentences).

## Runtime model format

The source TSV is packed at build time by `suborno_pack_lexicon` into
`lexicon.pack` (SUBDAT1): a **double-array trie** over Roman keys, a
**front-coded Bangla string pool**, and one **quantized weight byte**
per entry, with an FNV-1a checksum. The TSF runtime loads the pack
bytes once into heap memory owned by the engine and answers
completion and correction directly from those bytes — no parse step,
no per-entry allocation, and no JSON at runtime. (Heap-owned rather
than memory-mapped so the uninstaller can always delete the pack
file, even while an app still has the IME loaded.) The pack is
larger than the TSV (1.96 MB vs 1.30 MB on the shipped lexicon); the
trade is zero-copy queries and flat query cost. WFST training runs
once per process on a background thread after load — measured
seconds on the full lexicon, so it must never block TSF activation;
lexicon/next-word suggestions work immediately and WFST candidates
join in when training finishes.

## Measured (held-out, real data)

Linux x86-64, Release, shared VM — indicative, not a Windows latency
claim. Reproduce with `suborno_suggestion_eval` (see its header):

| Metric | Result |
|---|---|
| Lexicon correction top-1 / top-6 / MRR@6 | 0.45% / 0.95% / 0.006 |
| WFST beam decode top-1 / top-6 / MRR@6 | 12.05% / 23.21% / 0.160 |
| Combined candidates top-1 / top-6 / MRR@6 | 9.64% / 26.32% / 0.160 |
| False correction (displaced correct conversion) | 0 / 468 (0%) |
| Next-word top-1 / top-5 / MRR | 14.31% / 28.23% / 0.194 |
| Query latency p50 / p95 / p99 | 1.03 ms / 2.36 ms / 3.12 ms |
| Load (lexicon + next-word + WFST train) | ~0.50 s |
| Model size | lexicon.tsv 1.30 MB, lexicon.pack 1.96 MB, nextword.tsv 0.88 MB |

The lexicon-correction row is low because held-out pairs are by
construction absent from the lexicon; the WFST generalises to them.
Combined top-1 is mostly the rule conversion itself. Exact Dijkstra
decode measured 25 ms/query on this model and is kept only as the
reference; the keystroke path uses position-wise beam decode
(width 64).

## Remaining gates

1. Windows latency p50/p95/p99 and load time on real hardware.
2. Larger licence-clean training pairs (the AK-Freq + Wikidata filter
   caps the lexicon; IndicCorp rows stay excluded until their
   underlying-text licence is verified).
3. Next-word binary section in the pack (nextword.tsv is still parsed
   as text at load) and a pre-trained WFST section so load does not
   retrain.
4. Accuracy tuning: beam width, correction margin, per-layout
   evaluation.
