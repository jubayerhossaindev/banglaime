# Installer visual baseline (Figma truth, 2026-12-26)

Each PNG is the actual 760x800 installer window cropped from the
1280x1024 Figma/Stitch board at (261,112)-(1021,912); the outer
board background and shadow are excluded on purpose.

Known intentional differences from the design export, so a diff is
expected until the native window matches: the Welcome version pill
in the export reads ২.০ while the product version is ০.১.০ (owner
decision 2026-12-26), and theme choices are Light/Dark/Green, not
Light/Dark/System.

Compare a CI screenshot directory with:

    python3 scripts/visual_compare.py tests/visual/baseline/installer <screenshot-dir>

Same-to-same PASS requires SSIM >= 0.99 and pixel diff <= 1% per
screen. Anything else is FAIL, never rounded up.
