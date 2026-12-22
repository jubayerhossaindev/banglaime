# Engine suggestion layer: trie, smart correction, next-word, WFST

Status: core library implemented and unit-tested; **not yet wired into
the typing path**. Integration is gated on a licence-verified lexicon
and held-out accuracy numbers (below). Nothing in this layer changes
current typing behaviour until that gate passes.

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
| AI4Bharat Aksharantar (`ben`) | ~1.34M Roman↔Bangla pairs | CC BY (manual part), CC0 (mined part) | **Primary training pairs.** Exclude any Dakshina-sourced rows to keep share-alike out |
| BanglaTLit | 42.7k romanised chat samples | MIT (repository) | Casual spelling variants; audit upstream comment provenance before shipping derived data |
| LibreOffice hunspell `bn_BD` | Bangla spelling dictionary | GPL-2.0-or-later | Bangla word inventory / spell-check lexicon (no Roman keys, no frequency) |
| Bengali Wikipedia / Wiktionary | Text and entries | CC BY-SA 4.0 | Corpus frequency and next-word counts only if share-alike obligations for the derived tables are accepted and documented |
| Google Dakshina | Romanisation lexicons + sentences | CC BY-SA 4.0 | **Evaluation only** (held-out test), not training, to avoid share-alike in the shipped model |
| Tatoeba (Bangla) | Sentences | CC BY 2.0 FR | Small next-word corpus supplement |

Rules: every shipped table carries its provenance file; attribution
for CC BY material goes in `LICENSES/THIRD_PARTY_NOTICES.md`; a source
whose licence cannot be verified at its primary location does not
enter the build.

Build example:

```text
python scripts/build_suggestion_data.py \
  --pairs pairs.tsv --corpus corpus.txt \
  --provenance provenance.json --out-dir resources/suggestion
```

Outputs `lexicon.tsv` (`roman<TAB>bangla<TAB>frequency`),
`nextword.tsv` (bigram/trigram counts), and `provenance.json`.
Identical inputs produce byte-identical outputs.

## Measured so far (local, synthetic)

Linux x86-64, `-O2`, shared VM — indicative only, not a Windows
latency claim:

- 100,000-entry synthetic lexicon: load ≈ 112 ms; broad-prefix
  completion ≈ 16 µs/query; smart correction ≈ 63 µs/query.
- Joint-sequence model trained on 40 hand-written pairs, tested on 10
  held-out compound combinations: top-1 9/10, top-6 10/10,
  decode ≈ 180 µs/query. This proves the mechanism, not accuracy on
  real data.

## Integration gates (in order)

1. Build a real lexicon (target ≥ 30k surface forms) from the verified
   sources above; record provenance and attribution.
2. Held-out evaluation harness: phonetic top-1/top-6 and MRR@6,
   correction success and **false-correction rate**, next-word
   top-1/top-5, per layout; latency p50/p95/p99 on Windows.
3. Wire into `ImeEngine::BuildCandidates()` behind a setting:
   learnt choice first, rule-based conversion preserved, suggestion
   candidates fill the remaining slots up to six. No silent
   autocorrect: a correction may rank first only past a measured
   score margin.
4. Next-word from the same tables, replacing the hand-written
   bigrams; personal learnt bigrams keep priority and stay local.
5. Compact binary model pack (versioned, checksummed, memory-mapped)
   once table sizes justify it; TSV loading is the interim format.

Each step is separately mergeable and separately disableable. A step
without held-out numbers is not done.
