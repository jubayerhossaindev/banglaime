# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Suborno IME Authors
#
# Local logic test for the .sbd file association decision mirrored
# in apps/installer/InstallerEngine.cpp and the cleanup helper
# (--claim-sbd-association-if-unclaimed / --remove-sbd-association-if-ours).
#
# .sbd is shared with unrelated software (Thunderbird mail folders,
# DNASTAR SeqBuilder, Superbase, discontinued Microsoft Office
# Accounting), so Suborno claims the .sbd default only when it is
# unclaimed or already ours, and uninstall removes it only while it
# still points at Suborno.BinaryDictionary. The ProgId itself is
# always registered, which only adds an "Open with" choice.
#
# Pure decision logic: runs anywhere pwsh runs, no registry access.
# The native engine and cleanup helper are also checked for the
# association entries so the mirror cannot silently drift.

$ErrorActionPreference = 'Stop'
$script:OurProgId = 'Suborno.BinaryDictionary'

function Get-SbdClaimDecision {
    param(
        [AllowEmptyString()][string]$ExistingProgId,
        [AllowEmptyString()][string]$UserChoiceProgId
    )
    if ($UserChoiceProgId -and $UserChoiceProgId -ne $script:OurProgId) {
        return $false
    }
    if ($ExistingProgId -and $ExistingProgId -ne $script:OurProgId) {
        return $false
    }
    return $true
}

function Get-SbdUninstallDecision {
    param([AllowEmptyString()][string]$ExistingProgId)
    return ($ExistingProgId -eq $script:OurProgId)
}

$failures = 0
function Assert-Decision {
    param([string]$Name, [bool]$Actual, [bool]$Expected)
    if ($Actual -ne $Expected) {
        Write-Host "FAIL $Name expected=$Expected actual=$Actual"
        $script:failures++
    } else {
        Write-Host "PASS $Name"
    }
}

# Install: claim only when unclaimed or already ours.
Assert-Decision 'claim-when-unclaimed' (Get-SbdClaimDecision '' '') $true
Assert-Decision 'claim-when-already-ours' (Get-SbdClaimDecision $script:OurProgId '') $true
Assert-Decision 'keep-other-owner' (Get-SbdClaimDecision 'Thunderbird.SBD' '') $false
Assert-Decision 'keep-user-choice' (Get-SbdClaimDecision '' 'SeqBuilder.Document') $false
Assert-Decision 'keep-user-choice-over-unclaimed' (Get-SbdClaimDecision $script:OurProgId 'Superbase.Data') $false
Assert-Decision 'claim-when-user-choice-ours' (Get-SbdClaimDecision '' $script:OurProgId) $true

# Uninstall: remove only while still ours.
Assert-Decision 'uninstall-removes-ours' (Get-SbdUninstallDecision $script:OurProgId) $true
Assert-Decision 'uninstall-keeps-other' (Get-SbdUninstallDecision 'Thunderbird.SBD') $false
Assert-Decision 'uninstall-keeps-unclaimed' (Get-SbdUninstallDecision '') $false

# Native mirror: engine registers the ProgId/OpenWith choice; the
# original-user cleanup helper owns claim/remove decisions.
$enginePath = Join-Path $PSScriptRoot '..\..\apps\installer\InstallerEngine.cpp'
$engine = Get-Content -LiteralPath $enginePath -Raw
foreach ($required in @(
        'Suborno.BinaryDictionary',
        'Suborno Binary Dictionary',
        'DefaultIcon',
        '--verify-dictionary',
        'OpenWithProgids',
        'SHChangeNotify',
        '--claim-sbd-association-if-unclaimed',
        '--remove-sbd-association-if-ours')) {
    if ($engine -notmatch [regex]::Escape($required)) {
        Write-Host "FAIL installer-missing $required"
        $failures++
    } else {
        Write-Host "PASS installer-has $required"
    }
}
# The machine phase must never write the .sbd default directly; only
# the original-user claim helper may do that after its checks.
if ($engine -match 'WriteRegistryString\(HKEY_LOCAL_MACHINE,\s*std::wstring\(kClassesRoot\) \+ L"\.sbd"') {
    Write-Host 'FAIL installer-claim-guarded'
    $failures++
} else {
    Write-Host 'PASS installer-claim-guarded'
}

if ($failures -gt 0) {
    throw "sbd association logic test failed: $failures failure(s)"
}
Write-Host 'sbd association logic: all PASS'
