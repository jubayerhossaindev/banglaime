#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
"""SSIM + pixel-diff for installer screenshots vs Figma baseline.

Usage: visual_compare.py <baseline-dir> <candidate-dir>
Candidate files: <screen>.png or <theme>-<screen>.png (light only
is compared to the light Figma baseline). Exit 0 only if every
compared screen has SSIM >= 0.99 and pixel diff <= 1%.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def ssim(a: np.ndarray, b: np.ndarray) -> float:
    a = a.astype(np.float64)
    b = b.astype(np.float64)
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    mu_a, mu_b = a.mean(), b.mean()
    var_a, var_b = a.var(), b.var()
    cov = ((a - mu_a) * (b - mu_b)).mean()
    return float(((2 * mu_a * mu_b + c1) * (2 * cov + c2)) /
                 ((mu_a**2 + mu_b**2 + c1) * (var_a + var_b + c2)))


def main() -> int:
    baseline_dir, candidate_dir = Path(sys.argv[1]), Path(sys.argv[2])
    failures = 0
    compared = 0
    for baseline in sorted(baseline_dir.glob("*.png")):
        candidates = [candidate_dir / baseline.name,
                      candidate_dir / f"light-{baseline.name}"]
        candidate = next((c for c in candidates if c.exists()), None)
        if candidate is None:
            print(f"MISSING {baseline.stem}: no candidate screenshot")
            failures += 1
            continue
        base = np.asarray(Image.open(baseline).convert("RGB"))
        cand = np.asarray(Image.open(candidate).convert("RGB"))
        if base.shape != cand.shape:
            print(f"FAIL {baseline.stem}: size {cand.shape[1]}x{cand.shape[0]} "
                  f"!= baseline {base.shape[1]}x{base.shape[0]}")
            failures += 1
            continue
        compared += 1
        gray_base = base.mean(axis=2)
        gray_cand = cand.mean(axis=2)
        score = ssim(gray_base, gray_cand)
        diff = float((np.abs(base.astype(int) - cand.astype(int)).max(axis=2) > 16).mean() * 100)
        ok = score >= 0.99 and diff <= 1.0
        print(f"{'PASS' if ok else 'FAIL'} {baseline.stem}: SSIM={score:.4f} "
              f"pixel-diff={diff:.2f}% (need SSIM>=0.99, diff<=1%)")
        failures += 0 if ok else 1
    print(f"compared={compared} failures={failures}")
    return 0 if failures == 0 and compared > 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
