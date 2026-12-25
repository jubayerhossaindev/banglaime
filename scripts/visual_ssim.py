# SPDX-FileCopyrightText: 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
"""Visual-regression comparison: SSIM + pixel diff, hard gate.

Usage: visual_ssim.py BASELINE.png ACTUAL.png [--ssim 0.99] [--diff 1.0]

Exit 0 only when SSIM >= threshold AND differing pixels <= percent.
Thresholds are never raised to make a failing screen pass; a FAIL
means the screen changed and a human must approve a new baseline.
"""
import argparse
import sys

import numpy as np
from PIL import Image


def load_gray(path):
    return np.asarray(Image.open(path).convert("L"), dtype=np.float64)


def ssim(a, b):
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    mu_a, mu_b = a.mean(), b.mean()
    var_a, var_b = a.var(), b.var()
    cov = ((a - mu_a) * (b - mu_b)).mean()
    return float(
        ((2 * mu_a * mu_b + c1) * (2 * cov + c2))
        / ((mu_a**2 + mu_b**2 + c1) * (var_a + var_b + c2))
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline")
    parser.add_argument("actual")
    parser.add_argument("--ssim", type=float, default=0.99)
    parser.add_argument("--diff", type=float, default=1.0)
    args = parser.parse_args()

    base_img = Image.open(args.baseline).convert("RGB")
    actual_img = Image.open(args.actual).convert("RGB")
    if base_img.size != actual_img.size:
        print(f"FAIL size {actual_img.size} != baseline {base_img.size}")
        return 1
    a, b = load_gray(args.baseline), load_gray(args.actual)
    score = ssim(a, b)
    diff_pct = float((np.abs(a - b) > 16).mean() * 100.0)
    ok = score >= args.ssim and diff_pct <= args.diff
    print(
        f"{'PASS' if ok else 'FAIL'} SSIM={score:.4f} "
        f"(>={args.ssim}) pixel-diff={diff_pct:.3f}% (<={args.diff}%) "
        f"{args.actual}"
    )
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
