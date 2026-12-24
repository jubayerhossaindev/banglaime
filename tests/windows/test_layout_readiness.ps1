# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Suborno IME Authors
#
# Regression test for the desktop E2E layout-aware readiness gate
# (scripts/windows/test_desktop_app_typing.ps1::Test-TsfLayoutApplied).
#
# CI 2026-12-24 run 51653755908: Chrome Khipro leg typed "baxla" but the
# engine was still on the previous Avro layout (expected kannada? no:
# 'বাংলা', got 'বাক্সলা') because the readiness gate only looked for an
# 'ActivateEx completed' line from the previous layout. The gate must
# require the target PID's LATEST state line, recorded after the layout
# switch baseline, to carry " layout=<id> imeEnabled=1 ".

$ErrorActionPreference = 'Stop'
$source = Join-Path $PWD 'scripts/windows/test_desktop_app_typing.ps1'

# 1. The full script must parse without syntax errors.
$tokens = $null; $errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($source, [ref]$tokens, [ref]$errors)
if ($errors.Count) {
  $errors | ForEach-Object { Write-Host "$($_.Extent.StartLineNumber): $($_.Message)" }
  throw 'Source parsing failed'
}

# 2. Load ONLY the pure functions under test (never execute the script body).
foreach ($name in @('Get-TsfPidLines', 'Test-TsfLayoutApplied')) {
  $astFn = $ast.Find({ param($node) $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq $name }, $true)
  if (-not $astFn) { throw "Function $name missing" }
  Invoke-Expression $astFn.Extent.Text
}

$tmp = Join-Path ([IO.Path]::GetTempPath()) ("suborno-layout-readiness-" + [Guid]::NewGuid().ToString('N') + '.log')
$script:TsfDiagnosticsPath = $tmp
$window = [pscustomobject]@{ Id = 4242 }

# Line shape mirrors SubornoTSF.cpp TraceTsfActivation() verbatim.
function New-TsfStateLine([string]$Phase, [int]$Pid, [int]$LayoutId, [int]$ImeEnabled) {
  return "2026-12-24T19:43:20.123 seq=7 tick=100 $Phase pid=$Pid tid=11 layout=$LayoutId imeEnabled=$ImeEnabled hr=0x00000000 key=0x0000000000000000"
}
function Set-Diag([string[]]$Lines) {
  [IO.File]::WriteAllLines($tmp, [string[]]$Lines)
}
function Assert-Gate([bool]$Expected, [string]$Message) {
  $actual = Test-TsfLayoutApplied $window 2 $script:baseline
  if ($actual -ne $Expected) {
    throw "LAYOUT-READINESS-FAIL: $Message (expected $Expected, got $actual)"
  }
  Write-Host "[PASS] $Message"
}

try {
  # Fresh target process: Khipro selected, covered layout, baseline 0.
  $script:baseline = 0
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 2 1))
  Assert-Gate $true 'fresh Khipro settings applied passes'

  # THE CI FAILURE MODE: only the previous Avro layout was ever applied.
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 1 1), (New-TsfStateLine 'ActivateEx completed' 4242 1 1))
  Assert-Gate $false 'stale previous-layout log alone cannot satisfy Khipro gate'

  # Baseline captured mid-log: Avro line before baseline, Khipro line after.
  $script:baseline = 1
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 1 1), (New-TsfStateLine 'settings applied' 4242 2 1))
  Assert-Gate $true 'layout state line recorded after baseline passes'

  # Khipro match only BEFORE baseline (old switch), newer state is another layout.
  $script:baseline = 1
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 2 1), (New-TsfStateLine 'settings applied' 4242 1 1))
  Assert-Gate $false 'pre-baseline Khipro match is ignored when newer state has another layout'

  # Negative baseline is treated as 0.
  $script:baseline = -1
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 2 1))
  Assert-Gate $true 'negative baseline is clamped to zero'

  # Matching layout but Bangla mode off is not ready.
  $script:baseline = 0
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 2 0))
  Assert-Gate $false 'layout match with imeEnabled=0 does not pass'

  # Another process's matching lines are ignored.
  Set-Diag @((New-TsfStateLine 'settings applied' 9999 2 1), (New-TsfStateLine 'ActivateEx completed' 4242 1 1))
  Assert-Gate $false 'matching lines from another pid are ignored'

  # Latest state line wins even when earlier state matched.
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 2 1), (New-TsfStateLine 'ActivateEx completed' 4242 1 1))
  Assert-Gate $false 'latest state line (wrong layout) overrides earlier Khipro match'

  # Non-state trace lines after the state line do not clear the match.
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 1 1), (New-TsfStateLine 'ActivateEx completed' 4242 2 1),
    "2026-12-24T19:43:20.456 seq=8 tick=110 OnTestKeyDown pid=4242 tid=11 layout=2 imeEnabled=1 hr=0x00000000 key=0x00000062")
  Assert-Gate $true 'non-state trace lines after the state line do not clear the match'

  # Settle-guard scenario: a queued stale reload flips the latest state back.
  Set-Diag @((New-TsfStateLine 'settings applied' 4242 2 1))
  Assert-Gate $true 'first observation sees applied Khipro layout'
  [IO.File]::AppendAllText($tmp, (New-TsfStateLine 'settings applied' 4242 1 1) + "`n")
  Assert-Gate $false 'stale reload arriving later flips the gate back to false (settle re-check catches it)'
}
finally {
  Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue
}

Write-Host 'LAYOUT-READINESS-OK'
