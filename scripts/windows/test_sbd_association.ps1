# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Suborno IME Authors
#
# Local logic test for the .sbd file association decision mirrored
# in installer/windows/suborno_installer.iss
# (ShouldClaimSbdExtension / RemoveSbdAssociationIfOurs).
#
# .sbd is shared with unrelated software (Thunderbird mail folders,
# DNASTAR SeqBuilder, Superbase, discontinued Microsoft Office
# Accounting), so Suborno claims the .sbd default only when it is
# unclaimed or already ours, and uninstall removes it only while it
# still points at Suborno.BinaryDictionary. The ProgId itself is
# always registered, which only adds an "Open with" choice.
#
# Pure decision logic: runs anywhere pwsh runs, no registry access.
# The installer script itself is also checked for the association
# entries so the mirror cannot silently drift.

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

# Installer mirror: the .iss must carry the same contract.
$issPath = Join-Path $PSScriptRoot '..\..\installer\windows\suborno_installer.iss'
$iss = Get-Content -LiteralPath $issPath -Raw
foreach ($required in @(
        'Suborno.BinaryDictionary',
        'Suborno Binary Dictionary',
        'DefaultIcon',
        '--verify-dictionary',
        'OpenWithProgids',
        'ShouldClaimSbdExtension',
        'RemoveSbdAssociationIfOurs',
        'ChangesAssociations=yes')) {
    if ($iss -notmatch [regex]::Escape($required)) {
        Write-Host "FAIL installer-missing $required"
        $failures++
    } else {
        Write-Host "PASS installer-has $required"
    }
}
# The .sbd default entry must be guarded by the claim check, never
# written unconditionally.
if ($iss -match 'Subkey: "\.sbd";[^
]*Check: ShouldClaimSbdExtension') {
    Write-Host 'PASS installer-claim-guarded'
} else {
    Write-Host 'FAIL installer-claim-guarded'
    $failures++
}

if ($failures -gt 0) {
    throw "sbd association logic test failed: $failures failure(s)"
}
Write-Host 'sbd association logic: all PASS'
