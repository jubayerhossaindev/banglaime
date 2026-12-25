# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
# Generate SBOM (SPDX 2.3 JSON + CycloneDX JSON) with Syft on Windows.
# Usage: pwsh scripts/generate_sbom.ps1 [-ScanDir dist\staging-x64]
param([string]$ScanDir = ".")
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force dist\sbom | Out-Null
if (-not (Get-Command syft -ErrorAction SilentlyContinue)) {
  throw "syft not found. Install: winget install Anchore.Syft"
}
$version = if ($env:SUBORNO_VERSION) { $env:SUBORNO_VERSION } else { (Select-String -Path (Join-Path $PSScriptRoot "..\src\core\common\SubornoVersion.h") -Pattern 'kString = "([^"]+)"').Matches[0].Groups[1].Value }
syft scan "dir:$ScanDir" --source-name suborno-ime --source-version $version `
  --exclude "./build/**" --exclude "./dist/**" --exclude "./.git/**" `
  -o "spdx-json=dist/sbom/sbom.spdx.json" `
  -o "cyclonedx-json=dist/sbom/sbom.cyclonedx.json"
if ($LASTEXITCODE -ne 0) { throw "syft failed: $LASTEXITCODE" }
Write-Host "PASS: dist/sbom/sbom.spdx.json + dist/sbom/sbom.cyclonedx.json"
