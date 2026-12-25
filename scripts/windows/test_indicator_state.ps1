# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Indicator CI proof leg (log-only; no screenshot/video by user decision).
#
# What this proves, by registry/SPI readback only:
#   SeedPreInstall   : records the runner's original state, then seeds
#                      a deliberately VISIBLE pre-install state (LangBar
#                      ShowStatus=4 docked + legacy desktop language
#                      bar SPI TRUE) so the later assertions are
#                      discriminating instead of vacuously passing.
#   AssertUnchanged  : after fresh install / explicit Top Bar select /
#                      startup relaunch, the seeded state is UNCHANGED
#                      (ShowStatus=4, legacy SPI TRUE),
#                      HideLanguageIndicatorOptIn=0 and no Previous*
#                      marker exists: hiding is optional, default off,
#                      and install never touches the indicator. bn-BD
#                      carries exactly the single Suborno TIP and the
#                      TSF profile is registered only under 0x0845.
#   AssertOptInHidden: after the workflow writes the opt-in choice
#                      (the Settings checkbox value) and relaunches the
#                      host, ShowStatus=3 (Hidden), legacy bar SPI
#                      TRUE (legacy+Hidden combination),
#                      HideLanguageIndicatorOptIn=1, and the seeded
#                      previous values are saved exactly
#                      (PreviousLangBarShowStatus=4, ...Existed=1,
#                      PreviousLegacyLanguageBarEnabled=1).
#   AssertRestored   : after uninstall, ShowStatus and the legacy SPI
#                      are back to the seeded pre-install values, the
#                      saved Previous* markers removed,
#                      HideLanguageIndicatorOptIn=0, and no language
#                      entry still carries a Suborno TIP.
#
# What this does NOT prove: the Windows taskbar Input Indicator
# (ENG / Bangla text next to the clock) is a separate surface from the
# legacy desktop language bar and from LangBar ShowStatus. No
# documented Microsoft API reports whether that taskbar indicator is
# rendered, so registry/SPI readback can never prove the opt-in hid
# it. Every assert run prints that as an explicit [BLOCKED] line;
# taskbar-indicator absence still needs visual proof on a real PC.
# This script must never be cited as "indicator hidden" proof for the
# taskbar surface.
#
# The assert phases are read-only: they never write registry/SPI state
# to make themselves pass (no SPI_SET probe). Only SeedPreInstall
# writes, and only the pre-install state it then verifies by readback.
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [ValidateSet("SeedPreInstall", "AssertUnchanged", "AssertOptInHidden", "AssertRestored")]
  [string]$Phase,

  [Parameter(Mandatory = $true)]
  [string]$StatePath,

  [string]$PhaseLabel = "",

  [int]$TimeoutSeconds = 15
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$script:LangBarKey = "HKCU:\Software\Microsoft\CTF\LangBar"
$script:SubornoKey = "HKCU:\Software\Suborno"
$script:SubornoClsid = "{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
$script:SubornoProfileGuid = "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}"
$script:SubornoTip = "0845:" + $script:SubornoClsid + $script:SubornoProfileGuid
$script:LegacyProfileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)
# Seeded visible pre-install state: docked language bar + legacy bar on.
$script:SeededShowStatus = 4
$script:SeededLegacyEnabled = $true
$script:HiddenShowStatus = 3

if (-not ("SubornoIndicatorNative" -as [type])) {
  Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;

public static class SubornoIndicatorNative {
  [DllImport("user32.dll", SetLastError = true)]
  private static extern bool SystemParametersInfoW(
      uint action, uint param, IntPtr pvParam, uint winIni);

  [DllImport("user32.dll", SetLastError = true)]
  private static extern bool SystemParametersInfoW(
      uint action, uint param, out int pvParam, uint winIni);

  public static bool GetLegacyLanguageBarEnabled() {
    // SPI_GETSYSTEMLANGUAGEBAR = 0x1050: pvParam points at a BOOL.
    int enabled;
    if (!SystemParametersInfoW(0x1050, 0, out enabled, 0)) {
      throw new InvalidOperationException(
          "SPI_GETSYSTEMLANGUAGEBAR failed, error " +
          Marshal.GetLastWin32Error());
    }
    return enabled != 0;
  }

  public static void SetLegacyLanguageBarEnabled(bool enabled) {
    // SPI_SETSYSTEMLANGUAGEBAR = 0x1051: pvParam is the BOOL cast to a
    // pointer-sized value, NOT a pointer to a BOOL (Microsoft docs:
    // "Set pvParam to TRUE/FALSE"). Passing &value (a nonzero address)
    // enables the bar even when disabling.
    // SPIF_UPDATEINIFILE | SPIF_SENDCHANGE = 0x0001 | 0x0002.
    IntPtr value = new IntPtr(enabled ? 1 : 0);
    if (!SystemParametersInfoW(0x1051, 0, value, 0x0003)) {
      throw new InvalidOperationException(
          "SPI_SETSYSTEMLANGUAGEBAR failed, error " +
          Marshal.GetLastWin32Error());
    }
  }
}
"@
}

function Get-RegistryDword {
  param([string]$Path, [string]$Name)
  $item = Get-ItemProperty -LiteralPath $Path -Name $Name -ErrorAction SilentlyContinue
  if ($null -eq $item) { return $null }
  return [int]$item.$Name
}

function Format-Value {
  param($Value)
  if ($null -eq $Value) { return "<absent>" }
  return [string]$Value
}

function Get-IndicatorSnapshot {
  return [ordered]@{
    ShowStatus                        = Get-RegistryDword $script:LangBarKey "ShowStatus"
    LegacyLanguageBarEnabled          = [SubornoIndicatorNative]::GetLegacyLanguageBarEnabled()
    HideLanguageIndicatorOptIn        = Get-RegistryDword $script:SubornoKey "HideLanguageIndicatorOptIn"
    PreviousLangBarShowStatus         = Get-RegistryDword $script:SubornoKey "PreviousLangBarShowStatus"
    PreviousLangBarShowStatusExisted  = Get-RegistryDword $script:SubornoKey "PreviousLangBarShowStatusExisted"
    PreviousLegacyLanguageBarEnabled  = Get-RegistryDword $script:SubornoKey "PreviousLegacyLanguageBarEnabled"
  }
}

function Write-Snapshot {
  param([string]$Label, $Snapshot)
  $parts = @()
  foreach ($key in $Snapshot.Keys) {
    $parts += "$key=$(Format-Value $Snapshot[$key])"
  }
  Write-Host "[DIAG] indicator $Label`: $($parts -join ' ')"
}

function Get-LanguageEntryList {
  $entries = @()
  # Get-WinUserLanguageList returns the WinUserLanguageList collection
  # as a single object (callers use .Count/.RemoveAt/.Add on it);
  # foreach and the pipeline both see that one object and member
  # enumeration merges every LanguageTag/InputMethodTips (CI runs
  # 51672191838/51672827245/51673496725). Index it explicitly.
  $list = Get-WinUserLanguageList
  for ($index = 0; $index -lt $list.Count; $index++) {
    $language = $list[$index]
    $entries += [pscustomobject]@{
      LanguageTag     = [string]$language.LanguageTag
      InputMethodTips = @($language.InputMethodTips | ForEach-Object { [string]$_ })
    }
  }
  return $entries
}

function Write-RestoreEvidenceDiag {
  param([string]$Label)
  # StrictMode: direct property access throws when a value is absent,
  # which is exactly the state this diag exists to report.
  $item = Get-ItemProperty -LiteralPath $script:SubornoKey -ErrorAction SilentlyContinue
  $get = { param($Name) $prop = $item.PSObject.Properties[$Name]; if ($null -eq $prop) { "<absent>" } else { $prop.Value } }
  $names = if ($null -eq $item) { "<no key>" } else { ($item.PSObject.Properties.Name | Sort-Object) -join ',' }
  Write-Host "[DIAG] indicator $Label SubornoValueNames=$names"
  $wow = Get-ItemProperty -LiteralPath "HKCU:\Software\WOW6432Node\Suborno" -ErrorAction SilentlyContinue
  $wowNames = if ($null -eq $wow) { "<no key>" } else { ($wow.PSObject.Properties.Name | Sort-Object) -join ',' }
  Write-Host "[DIAG] indicator $Label Wow6432SubornoValueNames=$wowNames"
  Write-Host "[DIAG] indicator $Label RestoreDefaultEvidence=$(& $get 'RestoreDefaultEvidence') DefaultTipLastResult=$(& $get 'DefaultTipLastResult') DefaultTipConfigured=$(& $get 'DefaultTipConfigured') PreviousInputConfiguration=$((& $get 'PreviousInputConfiguration') -join ';') PreviousDefaultInputMethod=$(& $get 'PreviousDefaultInputMethod') CaptureDiag=$(& $get 'CaptureDiag') HideLanguageIndicatorOptIn=$(& $get 'HideLanguageIndicatorOptIn') PreviousLangBarShowStatusExisted=$(& $get 'PreviousLangBarShowStatusExisted')"
}

function Write-LanguageDiag {
  param([string]$Label)
  try {
    $list = Get-LanguageEntryList | ForEach-Object {
      $_.LanguageTag + "(" + ($_.InputMethodTips -join ",") + ")"
    }
    Write-Host "[DIAG] indicator $Label languageList=$($list -join ' ')"
  } catch {
    Write-Host "[DIAG] indicator $Label languageList read failed: $($_.Exception.Message)"
  }
  try {
    $option = Get-WinLanguageBarOption
    Write-Host "[DIAG] indicator $Label Get-WinLanguageBarOption: $($option | Out-String)"
  } catch {
    Write-Host "[DIAG] indicator $Label Get-WinLanguageBarOption failed: $($_.Exception.Message)"
  }
}

function Write-TaskbarBlockedLine {
  Write-Host "[BLOCKED] Taskbar Input Indicator (ENG/Bangla next to the clock): no documented API reports whether it is rendered; ShowStatus/SPI readback covers only the legacy desktop language bar surface. Taskbar absence is NOT proven here and still needs visual proof on a real PC."
}

function Test-ProfileState {
  $mismatches = @()
  $entries = Get-LanguageEntryList
  $bangla = @($entries | Where-Object { $_.LanguageTag -ieq "bn-BD" })
  if ($bangla.Count -ne 1) {
    $mismatches += "bn-BD language entries=$($bangla.Count), expected exactly 1"
  } elseif (@($bangla[0].InputMethodTips | Where-Object { $_ -ceq $script:SubornoTip }).Count -ne 1) {
    $mismatches += "bn-BD InputMethodTips=[$($bangla[0].InputMethodTips -join ',')] does not contain exact TIP $($script:SubornoTip)"
  }
  foreach ($entry in $entries) {
    foreach ($tip in $entry.InputMethodTips) {
      foreach ($legacyGuid in $script:LegacyProfileGuids) {
        if ($tip.IndexOf($legacyGuid, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
          $mismatches += "legacy profile TIP still in language list: $($entry.LanguageTag) $tip"
        }
      }
    }
  }

  $profileRoot = "Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\CTF\TIP\" +
    $script:SubornoClsid + "\LanguageProfile"
  $registeredLanguageIds = @()
  if (Test-Path -LiteralPath $profileRoot) {
    $registeredLanguageIds = @(Get-ChildItem -LiteralPath $profileRoot -ErrorAction Stop |
      Select-Object -ExpandProperty PSChildName)
  }
  if ($registeredLanguageIds.Count -ne 1 -or $registeredLanguageIds[0] -ine "0x00000845") {
    $found = if ($registeredLanguageIds.Count -gt 0) { $registeredLanguageIds -join ", " } else { "<none>" }
    $mismatches += "TSF LanguageProfile language IDs=[$found], expected only 0x00000845"
  } else {
    $banglaProfileBase = Join-Path $profileRoot "0x00000845"
    if (-not (Test-Path -LiteralPath (Join-Path $banglaProfileBase $script:SubornoProfileGuid))) {
      $mismatches += "single Suborno profile $($script:SubornoProfileGuid) missing under 0x0845"
    }
    foreach ($legacyGuid in $script:LegacyProfileGuids) {
      if (Test-Path -LiteralPath (Join-Path $banglaProfileBase $legacyGuid)) {
        $mismatches += "legacy TSF profile still registered under 0x0845: $legacyGuid"
      }
    }
  }

  return $mismatches
}

function Test-UnchangedState {
  $mismatches = @()
  $snapshot = Get-IndicatorSnapshot
  if ($snapshot.ShowStatus -ne $script:SeededShowStatus) {
    $mismatches += "ShowStatus=$(Format-Value $snapshot.ShowStatus), expected unchanged seeded $($script:SeededShowStatus) (install must not hide the indicator by default)"
  }
  if (-not $snapshot.LegacyLanguageBarEnabled) {
    $mismatches += "SPI_GETSYSTEMLANGUAGEBAR=False, expected True (seeded legacy bar unchanged)"
  }
  if ($snapshot.HideLanguageIndicatorOptIn -ne 0) {
    $mismatches += "HideLanguageIndicatorOptIn=$(Format-Value $snapshot.HideLanguageIndicatorOptIn), expected 0 (optional, default off)"
  }
  foreach ($name in @("PreviousLangBarShowStatus",
                      "PreviousLangBarShowStatusExisted",
                      "PreviousLegacyLanguageBarEnabled")) {
    if ($null -ne $snapshot[$name]) {
      $mismatches += "$name=$(Format-Value $snapshot[$name]), expected absent before opt-in (nothing captured, nothing to restore)"
    }
  }
  $mismatches += Test-ProfileState
  return [pscustomobject]@{ Snapshot = $snapshot; Mismatches = $mismatches }
}

function Test-OptInHiddenState {
  $mismatches = @()
  $snapshot = Get-IndicatorSnapshot
  if ($snapshot.ShowStatus -ne $script:HiddenShowStatus) {
    $mismatches += "ShowStatus=$(Format-Value $snapshot.ShowStatus), expected 3 (Hidden) after opt-in"
  }
  if (-not $snapshot.LegacyLanguageBarEnabled) {
    $mismatches += "SPI_GETSYSTEMLANGUAGEBAR=False, expected True (legacy bar ON with Hidden after opt-in)"
  }
  if ($snapshot.HideLanguageIndicatorOptIn -ne 1) {
    $mismatches += "HideLanguageIndicatorOptIn=$(Format-Value $snapshot.HideLanguageIndicatorOptIn), expected 1"
  }
  if ($snapshot.PreviousLangBarShowStatus -ne $script:SeededShowStatus) {
    $mismatches += "PreviousLangBarShowStatus=$(Format-Value $snapshot.PreviousLangBarShowStatus), expected seeded $($script:SeededShowStatus)"
  }
  if ($snapshot.PreviousLangBarShowStatusExisted -ne 1) {
    $mismatches += "PreviousLangBarShowStatusExisted=$(Format-Value $snapshot.PreviousLangBarShowStatusExisted), expected 1"
  }
  if ($snapshot.PreviousLegacyLanguageBarEnabled -ne 1) {
    $mismatches += "PreviousLegacyLanguageBarEnabled=$(Format-Value $snapshot.PreviousLegacyLanguageBarEnabled), expected 1 (seeded legacy bar was ON)"
  }
  $mismatches += Test-ProfileState
  return [pscustomobject]@{ Snapshot = $snapshot; Mismatches = $mismatches }
}

function Test-RestoredState {
  $mismatches = @()
  $snapshot = Get-IndicatorSnapshot
  if ($snapshot.ShowStatus -ne $script:SeededShowStatus) {
    $mismatches += "ShowStatus=$(Format-Value $snapshot.ShowStatus), expected restored seeded $($script:SeededShowStatus)"
  }
  if (-not $snapshot.LegacyLanguageBarEnabled) {
    $mismatches += "SPI_GETSYSTEMLANGUAGEBAR=False, expected True (seeded legacy desktop language bar restored ON)"
  }
  if ($snapshot.HideLanguageIndicatorOptIn -ne 0) {
    $mismatches += "HideLanguageIndicatorOptIn=$(Format-Value $snapshot.HideLanguageIndicatorOptIn), expected explicit 0 after uninstall restore (opt-in cleared, reinstall must not re-hide)"
  }
  foreach ($name in @("PreviousLangBarShowStatus",
                      "PreviousLangBarShowStatusExisted",
                      "PreviousLegacyLanguageBarEnabled")) {
    if ($null -ne $snapshot[$name]) {
      $mismatches += "$name=$(Format-Value $snapshot[$name]), expected absent after uninstall restore"
    }
  }
  foreach ($entry in Get-LanguageEntryList) {
    foreach ($tip in $entry.InputMethodTips) {
      if ($tip.IndexOf($script:SubornoClsid, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
        $mismatches += "Suborno TIP still in language list after uninstall: $($entry.LanguageTag) $tip"
      }
    }
  }
  return [pscustomobject]@{ Snapshot = $snapshot; Mismatches = $mismatches }
}

$label = if ($PhaseLabel) { $PhaseLabel } else { $Phase }

if ($Phase -eq "SeedPreInstall") {
  $original = Get-IndicatorSnapshot
  Write-Snapshot "pre-seed original" $original
  Write-LanguageDiag "pre-seed original"

  if (-not (Test-Path -LiteralPath $script:LangBarKey)) { New-Item -Path $script:LangBarKey | Out-Null }
  New-ItemProperty -LiteralPath $script:LangBarKey -Name "ShowStatus" `
    -PropertyType DWord -Value $script:SeededShowStatus -Force | Out-Null
  [SubornoIndicatorNative]::SetLegacyLanguageBarEnabled($script:SeededLegacyEnabled)
  Start-Sleep -Milliseconds 500

  $seeded = Get-IndicatorSnapshot
  Write-Snapshot "seeded pre-install" $seeded
  if ($seeded.ShowStatus -ne $script:SeededShowStatus) {
    throw "Indicator seed failed: ShowStatus=$(Format-Value $seeded.ShowStatus), expected $($script:SeededShowStatus)."
  }
  if (-not $seeded.LegacyLanguageBarEnabled) {
    throw "Indicator seed failed: SPI_GETSYSTEMLANGUAGEBAR=False after SPI_SET(TRUE); the seeded visible state did not stick on this runner, so hidden/restored readback would not be discriminating."
  }
  $state = [ordered]@{
    seededShowStatus       = $script:SeededShowStatus
    seededLegacyEnabled    = $script:SeededLegacyEnabled
    originalShowStatus     = $original.ShowStatus
    originalLegacyEnabled  = $original.LegacyLanguageBarEnabled
  }
  $state | ConvertTo-Json | Set-Content -LiteralPath $StatePath -Encoding UTF8
  Write-Host "[PASS] Indicator pre-install state seeded and read back: ShowStatus=$($script:SeededShowStatus) (docked), legacy desktop language bar ON. Fresh install must leave both unchanged; opt-in must apply legacy+Hidden; uninstall must restore both."
  exit 0
}

if (-not (Test-Path -LiteralPath $StatePath)) {
  throw "Indicator state file missing: $StatePath (SeedPreInstall must run before install)."
}
$state = Get-Content -LiteralPath $StatePath -Raw | ConvertFrom-Json
if ([int]$state.seededShowStatus -ne $script:SeededShowStatus -or
    [bool]$state.seededLegacyEnabled -ne $script:SeededLegacyEnabled) {
  throw "Indicator state file does not match the seeded contract: $($state | ConvertTo-Json -Compress)"
}

$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
$result = $null
do {
  if ($Phase -eq "AssertUnchanged") { $result = Test-UnchangedState }
  elseif ($Phase -eq "AssertOptInHidden") { $result = Test-OptInHiddenState }
  else { $result = Test-RestoredState }
  if ($result.Mismatches.Count -eq 0) { break }
  Write-Snapshot "$label poll" $result.Snapshot
  Start-Sleep -Milliseconds 500
} while ([DateTime]::UtcNow -lt $deadline)

Write-Snapshot $label $result.Snapshot
Write-RestoreEvidenceDiag $label
Write-LanguageDiag $label
Write-TaskbarBlockedLine

if ($result.Mismatches.Count -ne 0) {
  throw "Indicator $label readback failed: $($result.Mismatches -join '; ')"
}

if ($Phase -eq "AssertUnchanged") {
  Write-Host "[PASS] Indicator $label`: seeded state unchanged (ShowStatus=$($script:SeededShowStatus), legacy bar ON), HideLanguageIndicatorOptIn=0, no Previous* marker, bn-BD carries the exact single Suborno TIP, profile registered only under 0x0845."
} elseif ($Phase -eq "AssertOptInHidden") {
  Write-Host "[PASS] Indicator $label`: ShowStatus=3 (Hidden), legacy desktop language bar ON (SPI_GETSYSTEMLANGUAGEBAR=True), HideLanguageIndicatorOptIn=1, seeded previous state saved exactly (ShowStatus=$($script:SeededShowStatus), legacy=1). Taskbar indicator absence NOT proven (see BLOCKED line)."
} else {
  $bangla = @(Get-LanguageEntryList | Where-Object { $_.LanguageTag -ieq "bn-BD" })
  if ($bangla.Count -gt 0) {
    Write-Host "[BLOCKED] bn-BD language entry remains after uninstall without a Suborno TIP (tips: $($bangla[0].InputMethodTips -join ',')); entry removal is not proven by this leg."
  }
  Write-Host "[PASS] Indicator $label`: ShowStatus restored to seeded $($script:SeededShowStatus), legacy desktop language bar restored ON (SPI_GETSYSTEMLANGUAGEBAR=True), Previous* markers removed and HideLanguageIndicatorOptIn=0, no Suborno TIP remains in the language list."
}
exit 0
