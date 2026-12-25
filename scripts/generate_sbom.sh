#!/usr/bin/env sh
# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
# Generate SBOM (SPDX 2.3 JSON + CycloneDX JSON) with Syft.
# Usage: scripts/generate_sbom.sh [scan-dir]   (default: repo root)
set -eu
SCAN_DIR="${1:-.}"
OUT_DIR="dist/sbom"
mkdir -p "$OUT_DIR"
if ! command -v syft >/dev/null 2>&1; then
  echo "error: syft not found. Install: https://github.com/anchore/syft#installation" >&2
  exit 1
fi
syft scan "dir:$SCAN_DIR" \
  --source-name suborno-ime \
  --source-version "${SUBORNO_VERSION:-$(sed -n 's/.*kString = "\([^"]*\)".*/\1/p' "$(dirname "$0")/../src/core/common/SubornoVersion.h")}" \
  --exclude "./build/**" --exclude "./dist/**" --exclude "./.git/**" \
  -o "spdx-json=$OUT_DIR/sbom.spdx.json" \
  -o "cyclonedx-json=$OUT_DIR/sbom.cyclonedx.json"
echo "PASS: $OUT_DIR/sbom.spdx.json + $OUT_DIR/sbom.cyclonedx.json"
