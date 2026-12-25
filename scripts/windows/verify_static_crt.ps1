# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) Jubayer Hossain
# Verifies that shipped Suborno binaries do not import the dynamic MSVC CRT.
# The Windows Release build is configured with /MT; this gate prevents /MD regressions.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $DumpBinPath,

    [Parameter(Mandatory = $true)]
    [string] $BinaryDirectory,

    [string[]] $BinaryNames = @('Suborno.exe', 'SubornoIME.dll', 'SubornoTsfCleanup.exe')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $BinaryDirectory -PathType Container)) {
    throw "Binary staging directory does not exist: $BinaryDirectory"
}

$dumpBinCommand = Get-Command -Name $DumpBinPath -ErrorAction SilentlyContinue
if (-not $dumpBinCommand -and -not (Test-Path -LiteralPath $DumpBinPath -PathType Leaf)) {
    throw "dumpbin.exe was not found: $DumpBinPath"
}

$resolvedBinaryDirectory = (Resolve-Path -LiteralPath $BinaryDirectory).Path
$shippingBinaries = $BinaryNames

# Match release and debug variants, including version-suffixed CRT DLLs.
$runtimeImportPattern = '(?i)^\s*(?:MSVCP\d+D?(?:_[A-Z0-9]+)*|VCRUNTIME\d+D?(?:_[A-Z0-9]+)*|CONCRT\d+D?|MSVCR\d+D?|UCRTBASE(?:D)?|(?:API|EXT)-MS-WIN-CRT-[A-Z0-9-]+)\.DLL\s*$'

# Guard the guard itself: known dynamic CRT names must match, while normal
# Windows system DLLs must not be classified as MSVC/UCRT runtime imports.
$runtimeImportExamples = @(
    'MSVCP140.dll',
    'MSVCP140_1.dll',
    'MSVCP140D.dll',
    'MSVCP140D_ATOMIC_WAIT.dll',
    'VCRUNTIME140.dll',
    'VCRUNTIME140_1.dll',
    'VCRUNTIME140D.dll',
    'CONCRT140.dll',
    'MSVCR120.dll',
    'ucrtbase.dll',
    'ucrtbased.dll',
    'api-ms-win-crt-runtime-l1-1-0.dll',
    'ext-ms-win-crt-heap-l1-1-0.dll'
)
foreach ($example in $runtimeImportExamples) {
    if ($example -notmatch $runtimeImportPattern) {
        throw "Runtime-import detector regression: expected '$example' to be rejected."
    }
}

$allowedSystemDllExamples = @('KERNEL32.dll', 'USER32.dll', 'OLE32.dll', 'COMCTL32.dll')
foreach ($example in $allowedSystemDllExamples) {
    if ($example -match $runtimeImportPattern) {
        throw "Runtime-import detector regression: Windows system DLL '$example' was incorrectly classified."
    }
}
Write-Host '[PASS] Runtime-import detector recognizes release/debug CRT DLLs and allows Windows system DLLs.'

foreach ($binaryName in $shippingBinaries) {
    $binaryPath = Join-Path $resolvedBinaryDirectory $binaryName
    if (-not (Test-Path -LiteralPath $binaryPath -PathType Leaf)) {
        throw "Required shipping binary is missing: $binaryPath"
    }

    foreach ($inspectionMode in @('/DEPENDENTS', '/IMPORTS')) {
        $inspectionOutput = & $DumpBinPath $inspectionMode $binaryPath 2>&1 | Out-String
        $inspectionExitCode = $LASTEXITCODE
        if ($inspectionExitCode -ne 0) {
            throw "dumpbin $inspectionMode failed for $binaryName with exit code $inspectionExitCode. Output: $inspectionOutput"
        }

        $runtimeImports = @(
            $inspectionOutput -split '\r?\n' |
                Where-Object { $_ -match $runtimeImportPattern } |
                ForEach-Object { $_.Trim() } |
                Sort-Object -Unique
        )

        if ($runtimeImports.Count -gt 0) {
            throw "$binaryName still imports dynamic MSVC/UCRT runtime DLLs: $($runtimeImports -join ', ')"
        }
    }

    Write-Host "[PASS] $binaryName has no dynamic MSVC/UCRT runtime imports."
}

Write-Host '[PASS] Checked binaries are free of dynamic MSVC CRT imports.'
