# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$SubornoExePath,
  [Parameter(Mandatory=$true)][string]$ArtifactDirectory,
  [Parameter(Mandatory=$true)][string]$TypingReportPath,
  [Parameter(Mandatory=$true)][string]$TopbarTypingReportPath,
  [string]$CommitSha=$env:GITHUB_SHA,
  [switch]$IsolatedRunnerConfirmed
)
$ErrorActionPreference="Stop"
Set-StrictMode -Version 2.0
if(-not $IsolatedRunnerConfirmed){throw "A disposable interactive Windows runner must be explicitly confirmed."}
$SubornoExePath=(Resolve-Path -LiteralPath $SubornoExePath).Path
$ArtifactDirectory=[IO.Path]::GetFullPath($ArtifactDirectory)
New-Item -ItemType Directory -Path $ArtifactDirectory -Force|Out-Null

# Inventory is a mapping aid only: mapped files are not represented as
# individually tested unless a test assertion explicitly names them.
$root=(Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path
$manifestPath=Join-Path $PSScriptRoot "..\ui_surface_manifest.json"
$manifest=Get-Content -Raw -LiteralPath $manifestPath|ConvertFrom-Json
$sourceToSurface=@{}
foreach($surface in $manifest.surfaces){
  foreach($source in $surface.source){
    if(-not $sourceToSurface.ContainsKey([string]$source)){$sourceToSurface[[string]$source]=[System.Collections.Generic.List[string]]::new()}
    $sourceToSurface[[string]$source].Add([string]$surface.id)|Out-Null
  }
}
if(-not (Get-Command git -ErrorAction SilentlyContinue)){throw "git.exe is required for a complete tracked-file inventory."}
$tracked=@(& git -C $root ls-files 2>$null)
if($LASTEXITCODE -ne 0 -or -not $tracked.Count){throw "git ls-files failed or returned no tracked files."}
$inventory=foreach($file in $tracked){
  $surfaceIds=@()
  if($sourceToSurface.ContainsKey([string]$file)){$surfaceIds=@($sourceToSurface[[string]$file])}
  $kind=if($file -match '^apps/desktop/'){ "native-desktop-ui-source" } elseif($file -match '^tests/'){ "test-or-audit-source" } elseif($file -match '^.github/workflows/'){ "ci-workflow" } elseif($file -match '^src/'){ "engine-or-platform-source" } else { "project-or-support-file" }
  [pscustomobject]@{
    path=$file
    classification=$kind
    mapped_ui_surfaces=$surfaceIds
    surface_level_runtime_mapping=($surfaceIds.Count -gt 0)
    individually_executed_test_assertion=$false
    note=if($surfaceIds.Count -gt 0){"Covered at surface level by native audit; not a per-file code path proof."}else{"No native UI surface mapping; use build/static/unit/integration checks appropriate to file type."}
  }
}
$inventoryPath=Join-Path $ArtifactDirectory "coverage_inventory.csv"
$jsonInventoryPath=Join-Path $ArtifactDirectory "coverage_inventory.json"
$inventory|Export-Csv -LiteralPath $inventoryPath -NoTypeInformation -Encoding UTF8
$inventory|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $jsonInventoryPath -Encoding UTF8
Write-Host "Inventory: $($inventory.Count) tracked files; $(@($inventory|Where-Object{$_.surface_level_runtime_mapping}).Count) source files mapped to UI surfaces."

# Import real desktop typing results produced by the already-existing interactive
# E2E steps. The raw reports are kept as evidence; no profile activation log alone
# is interpreted as proof of text insertion.
$typingEvidence=[System.Collections.Generic.List[object]]::new()
$layouts=@("Avro Phonetic","Khipro","National (Jatiyo)","Probhat")
$required=@(
  @{suffix="NOTEPAD";label="Notepad";prefix="Notepad .txt - "},
  @{suffix="CHROME-INPUT";label="Chrome input";prefix="chrome input - "},
  @{suffix="CHROME-TEXTAREA";label="Chrome textarea";prefix="chrome textarea - "},
  @{suffix="EDGE-INPUT";label="Edge input";prefix="MicrosoftEdge input - "},
  @{suffix="EDGE-TEXTAREA";label="Edge textarea";prefix="MicrosoftEdge textarea - "},
  @{suffix="VSCODE";label="VS Code";prefix="VS Code .txt - "},
  @{suffix="TERMINAL";label="Windows Terminal";prefix="Windows Terminal PowerShell input - "}
)
if(-not (Test-Path -LiteralPath $TypingReportPath)){throw "Required desktop typing report missing: $TypingReportPath"}
if(-not (Test-Path -LiteralPath $TopbarTypingReportPath)){throw "Required physical Top Bar typing report missing: $TopbarTypingReportPath"}
# Reports are produced by Windows PowerShell with UTF-8 BOM and CRLF line endings.
# Normalize both before multiline regex validation so end-of-line anchors behave
# identically for Windows and Unix-generated evidence.
$typingText=[IO.File]::ReadAllText($TypingReportPath).TrimStart([char]0xFEFF)
$topbarText=[IO.File]::ReadAllText($TopbarTypingReportPath).TrimStart([char]0xFEFF)
$typingText=$typingText.Replace("`r`n","`n").Replace("`r","`n")
$topbarText=$topbarText.Replace("`r`n","`n").Replace("`r","`n")
foreach($layout in $layouts){
  $profileLine='^\[PASS\]\s+TSF read-only query confirmed active profile:\s+'+[regex]::Escape($layout)+'\.$'
  $topbarLine='^\[PASS\]\s+Top Bar click selected\s+'+[regex]::Escape($layout)+'\.$'
  foreach($check in @(
    @{id="PROFILE";pattern=$profileLine;source="topbar"},
    @{id="TOPBAR";pattern=$topbarLine;source="topbar"}
  )){
    $text=if($check.source -eq "topbar"){$topbarText}else{$typingText}
    $ok=[regex]::IsMatch($text,$check.pattern,[Text.RegularExpressions.RegexOptions]::Multiline)
    $typingEvidence.Add([pscustomobject]@{id="TYPING-$($layout.Replace(' ','-').ToUpperInvariant())-$($check.id)";name="$layout $($check.id)";status=if($ok){"PASS"}else{"FAIL"};source=$TopbarTypingReportPath})|Out-Null
  }
  foreach($check in $required){
    $pattern='^\[PASS\]\s+'+[regex]::Escape($check.prefix+$layout)+'(?:\s+-|$)'
    $ok=[regex]::IsMatch($topbarText,$pattern,[Text.RegularExpressions.RegexOptions]::Multiline)
    $typingEvidence.Add([pscustomobject]@{id="TYPING-$($layout.Replace(' ','-').ToUpperInvariant())-$($check.suffix)";name="$layout $($check.label)";status=if($ok){"PASS"}else{"FAIL"};source=$TopbarTypingReportPath})|Out-Null
  }
}
$typingJson=Join-Path $ArtifactDirectory "typing_evidence.json"
$typingEvidence|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $typingJson -Encoding UTF8
$typingFail=@($typingEvidence|Where-Object{$_.status -ne "PASS"}).Count
Write-Host "Imported typing assertions: $($typingEvidence.Count); missing/failed=$typingFail."
if($typingFail -gt 0){throw "Existing desktop/Top Bar typing evidence is incomplete. See $typingJson."}

# Execute the native UI driver on this same disposable interactive user session.
$uiScript=Join-Path $PSScriptRoot "audit_native_surfaces.ps1"
# The audit driver also writes screenshots, UIA snapshots, and other diagnostic
# objects to the success stream. Select its final structured summary explicitly
# rather than assuming that every emitted object has an 'assessment' property.
$uiOutput=@(& $uiScript -SubornoExePath $SubornoExePath -ArtifactDirectory $ArtifactDirectory -CommitSha $CommitSha -IsolatedRunnerConfirmed)
$uiReport=$uiOutput |
  Where-Object {
    $null -ne $_ -and
    $null -ne $_.PSObject.Properties["assessment"] -and
    $null -ne $_.PSObject.Properties["counts"] -and
    $null -ne $_.PSObject.Properties["total"]
  } |
  Select-Object -Last 1
if($null -eq $uiReport){throw "Native UI driver did not return a structured audit summary. Output objects: $($uiOutput.Count)."}

$summary=[pscustomobject]@{
  repository="jubayerhossaindev/banglaime"
  commit_sha=$CommitSha
  generated_utc=[DateTime]::UtcNow.ToString("o")
  tracked_file_count=$inventory.Count
  ui_surface_count=$manifest.surfaces.Count
  ui_surface_ids=@($manifest.surfaces|ForEach-Object{$_.id})
  typing_assertions=$typingEvidence.Count
  typing_failures=$typingFail
  ui_audit_assessment=$uiReport.assessment
  ui_audit_counts=$uiReport.counts
  artifacts=@("coverage_inventory.csv","coverage_inventory.json","typing_evidence.json","report.json","report.md","junit.xml","screenshots/","uia/","traces/")
}
$summary|ConvertTo-Json -Depth 10|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "entrypoint_summary.json") -Encoding UTF8
Write-Host "Primary E2E entrypoint completed: $($uiReport.assessment)"
Write-Host "UI runner results: PASS=$($uiReport.counts.PASS); FAIL=$($uiReport.counts.FAIL); BLOCKED=$($uiReport.counts.BLOCKED); NOT RUN=$($uiReport.counts.'NOT RUN')"
if($uiReport.counts.FAIL -gt 0){throw "Native UI runtime assertions failed. Review report.md and screenshots."}
# BLOCKED is not a pass: a UIA snapshot that never ran must not let CI
# report green (PARTIALLY VERIFIED used to exit 0). NOT RUN rows are the
# explicitly declared human/DPI/multi-monitor gaps and stay non-gating.
if($uiReport.counts.BLOCKED -gt 0){throw "Native UI audit has BLOCKED assertions; blocked evidence is not a pass. Review report.md."}
Write-Host "Artifacts: $ArtifactDirectory"
