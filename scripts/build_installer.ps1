# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Package the single-file full custom native setup. The payload is
# appended by Suborno's own suborno_payload_pack tool; no third-party
# installer compiler or runtime is used.
[CmdletBinding()]
param(
  [string]$StagingDir = "dist\staging-x64",
  [string]$SetupExe = "",
  [string]$PackExe = "",
  [string]$OutputDir = "dist\installer"
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
foreach ($name in @('StagingDir', 'SetupExe', 'PackExe', 'OutputDir')) {
  $value = Get-Variable -Name $name -ValueOnly
  if (-not [string]::IsNullOrWhiteSpace($value) -and
      -not [System.IO.Path]::IsPathRooted($value)) {
    Set-Variable -Name $name -Value (Join-Path (Get-Location).Path $value)
  }
}
Set-Location $repoRoot

function Find-FirstFile([string[]]$Candidates, [string]$Label) {
  foreach ($candidate in $Candidates) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
      return (Resolve-Path -LiteralPath $candidate).Path
    }
  }
  throw "$Label not found. Checked: $($Candidates -join ', ')"
}

if ([string]::IsNullOrWhiteSpace($SetupExe)) {
  $SetupExe = Find-FirstFile @(
    "build\windows-msvc-release\SubornoSetup.exe",
    "build\Release\SubornoSetup.exe",
    "build-windows\Release\SubornoSetup.exe"
  ) "Release SubornoSetup.exe"
}
if ([string]::IsNullOrWhiteSpace($PackExe)) {
  $PackExe = Find-FirstFile @(
    "build\windows-msvc-release\tools\suborno_payload_pack.exe",
    "build\windows-msvc-release\suborno_payload_pack.exe",
    "build\Release\suborno_payload_pack.exe",
    "build-windows\Release\suborno_payload_pack.exe",
    "build\tools\Release\suborno_payload_pack.exe"
  ) "Release suborno_payload_pack.exe"
}
foreach ($binary in @($SetupExe, $PackExe)) {
  if ($binary -match '\\Debug\\') {
    throw "Refusing to pack a Debug binary: $binary"
  }
}

$versionText = Get-Content -LiteralPath "cmake\Version.cmake" -Raw
if ($versionText -notmatch 'set\(SUBORNO_PROJECT_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"\)') {
  throw "Could not read SUBORNO_PROJECT_VERSION from cmake\Version.cmake"
}
$version = $Matches[1]

New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$output = Join-Path $OutputDir "Suborno-Setup-x64.exe"
& $PackExe "--setup=$SetupExe" "--output=$output" "--staging=$StagingDir" `
  "--manifest=apps\installer\payload-manifest.txt" "--version=$version"
if ($LASTEXITCODE -ne 0) {
  throw "Payload packing failed with exit code $LASTEXITCODE"
}

$verify = Start-Process -FilePath $output `
  -ArgumentList "--verify-payload --suppress-message-boxes" -Wait -PassThru
if ($verify.ExitCode -ne 0) {
  throw "Packed setup payload verification failed with exit code $($verify.ExitCode)"
}

$dumpbin = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
if (-not $dumpbin) {
  $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) `
    'Microsoft Visual Studio\Installer\vswhere.exe'
  if (Test-Path -LiteralPath $vswhere) {
    $vsInstall = & $vswhere -latest -products '*' `
      -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
      -property installationPath
    $toolset = Get-ChildItem (Join-Path $vsInstall 'VC\Tools\MSVC') -Directory |
      Sort-Object Name -Descending | Select-Object -First 1
    $candidate = Join-Path $toolset.FullName 'bin\Hostx64\x64\dumpbin.exe'
    if (Test-Path -LiteralPath $candidate) {
      $dumpbin = [pscustomobject]@{ Source = $candidate }
    }
  }
}
if (-not $dumpbin) {
  throw "dumpbin.exe not found; static CRT verification cannot run"
}
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
  "scripts\windows\verify_static_crt.ps1" -DumpBinPath $dumpbin.Source `
  -BinaryDirectory $OutputDir -BinaryNames @("Suborno-Setup-x64.exe")
if ($LASTEXITCODE -ne 0) {
  throw "Setup static CRT verification failed"
}

$hash = (Get-FileHash -LiteralPath $output -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Host "Built $output"
Write-Host "Suborno-Setup-x64.exe SHA256: $hash"
