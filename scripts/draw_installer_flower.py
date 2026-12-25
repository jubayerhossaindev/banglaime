#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
"""Draw the reference flower onto the Inno welcome banner bitmaps.

The reference welcome screen has a flower on the right side; the
generated wizard banner (logo, slogan, Bangla keyboard rows, falling
letters) shipped without one. Inno wizard images are fixed-size BMPs,
so the flower is baked into both banner scales here instead of being
drawn by Pascal Script at runtime. Deterministic and idempotent:
re-running paints the same opaque flower over the same pixels.

Usage: python3 scripts/draw_installer_flower.py
Requires Pillow (build-time only; nothing ships to the user PC).
"""

import math
from pathlib import Path

from PIL import Image, ImageDraw

ASSETS = Path(__file__).resolve().parent.parent / "installer" / "windows" / "assets"

PETAL = (232, 93, 117)  # soft red-pink, matches the banner dots
PETAL_EDGE = (198, 40, 40)  # brand red #C62828
CENTER = (242, 201, 76)  # warm yellow
STEM = (11, 122, 67)  # brand green #0B7A43
LEAF = (27, 158, 75)  # success green #1B9E4B


def draw_flower(image: Image.Image, scale: float) -> None:
    """Paint one flower on the banner's empty right side.

    Coordinates are authored on the 2x banner (328x628): centre
    (290, 388), clear of the slogan text (ends near x=260) and above
    the keyboard rows (start near y=470).
    """
    draw = ImageDraw.Draw(image)
    cx, cy = 290 * scale, 388 * scale
    petal_len, petal_wid = 21 * scale, 13 * scale
    # Stem first so petals and leaves sit on top of it.
    draw.line(
        [(cx, cy + 6 * scale), (cx - 4 * scale, cy + 62 * scale)],
        fill=STEM,
        width=max(2, round(4 * scale)),
    )
    # Two leaves on the stem.
    for sign, ly in ((-1, 34), (1, 48)):
        lx = cx + sign * 13 * scale
        draw.ellipse(
            [lx - 13 * scale, cy + (ly - 6) * scale,
             lx + 13 * scale, cy + (ly + 6) * scale],
            fill=LEAF,
        )
    # Six petals around the centre.
    for i in range(6):
        angle = math.radians(i * 60 - 90)
        px = cx + math.cos(angle) * petal_len * 0.72
        py = cy + math.sin(angle) * petal_len * 0.72
        draw.ellipse(
            [px - petal_wid / 2, py - petal_len / 2,
             px + petal_wid / 2, py + petal_len / 2],
            fill=PETAL,
            outline=PETAL_EDGE,
            width=max(1, round(2 * scale)),
        )
    r = 8 * scale
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=CENTER,
                 outline=PETAL_EDGE, width=max(1, round(2 * scale)))


def main() -> None:
    for name, scale in (("wizard-large.bmp", 0.5), ("wizard-large-2x.bmp", 1.0)):
        path = ASSETS / name
        image = Image.open(path).convert("RGB")
        draw_flower(image, scale)
        image.save(path, format="BMP")
        print(f"{name}: flower drawn, {image.size[0]}x{image.size[1]}")


if __name__ == "__main__":
    main()
