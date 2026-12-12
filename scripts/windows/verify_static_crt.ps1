# Verifies that shipped Suborno binaries do not import the dynamic MSVC CRT.
# The Windows build is configured with /MT; this check prevents accidental /MD regressions.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $DumpBinPath,

    [Parameter(Mandatory = $true)]
    [string] $BinaryDirectory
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
$shippingBinaries = @(
    'Suborno.exe',
    'SubornoTSF.dll'
)

# Reject the MSVC C/C++ runtime DLL families, including the requested
# MSVCP140.dll, VCRUNTIME140.dll and VCRUNTIME140_1.dll dependencies.
$runtimeImportPattern = '(?i)^\s*(?:MSVCP\d+(?:_[A-Z0-9]+)*|VCRUNTIME\d+(?:_[A-Z0-9]+)*|CONCRT\d+|MSVCR\d+|UCRTBASE|(?:API|EXT)-MS-WIN-CRT-[A-Z0-9-]+)\.DLL\s*$'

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

Write-Host "[PASS] Suborno.exe and SubornoTSF.dll are free of dynamic MSVC CRT imports."
