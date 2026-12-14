# 08 — Performance Audit

## Evidence

`tests/test_ime_engine.cpp` times asset loading and average transliteration and asserts a hard `avgUs < 500.0` bound inside the correctness suite. A previous Release run reported about 2.72 μs average over 2,000 runs; a concurrent ASan run reported 583.95 μs and failed that threshold. The latter is a timing failure, not an ASan memory diagnostic; CPU contention is plausible but not proven.

## Assessment

- Transliteration is on the synchronous per-keystroke TSF path; predictable bounded work and no avoidable heap/regex work matter.
- There is no separate benchmark target, stable runner policy, variance handling or performance history. One machine-specific threshold can fail under sanitizer/CI load.
- Dictionary and layout load are startup/initialization work; benchmark separately from individual key mapping.
- Windows TSF keystroke latency, multi-profile switching and candidate-window paint latency are **Not Verified** on this Linux host.

## Recommendations

1. Keep correctness tests deterministic; remove wall-clock pass/fail from unit tests or make it a coarse, controlled performance job.
2. Add Google Benchmark 1.10.0 only if baseline/profile evidence warrants it; report median/percentiles and environment.
3. Measure real Windows TSF input path (warm/cold, each layout, candidate UI); set target SLA from measurements, not assumed constants.
4. Preserve regression corpus and optimize only demonstrated hot paths.

**Priority P2.** No performance rewrite is justified by current evidence.

