# Icon provenance

| File | What it is | Origin | License |
|---|---|---|---|
| `suborno.svg` | Origami দন্ত্য স (U+09B8) app logo; `suborno.ico` is generated from it at build time by `scripts/windows/generate_suborno_icon.ps1` (see `cmake/SubornoIcon.cmake`) and used for the desktop app/tray, the TSF DLL language-bar/profile icon, and the installer | Original Suborno artwork | `GPL-3.0-or-later` |
| `avro.ico`, `borno.ico`, `jatiyo.ico`, `khipro.ico`, `probhat.ico` | Per-layout language-bar icons (blue shield with অ/ব/জ/ক্ষ/প্র) | BornoTSF-derived (Copyright (C) 2026 Jayed Ahsan Saad, <https://github.com/JayedAhsan/BornoTSF>) | `GPL-3.0-or-later` |

The former `BornoTSF.ico` (blue shield with ব) is no longer used or
shipped: every surface that referenced it now uses the generated
origami স icon above. The five per-layout icons remain BornoTSF-derived
GPL material until own replacements are approved; their attribution
above and in `docs/LICENSE_COMPLIANCE.md` must be preserved while they
ship.
