#requires -Version 5.1
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) Jubayer Hossain
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [string]$InstallDir,

  [Parameter(Mandatory = $true)]
  [string]$InstallerPath,

  [Parameter(Mandatory = $true)]
  [string]$LockHolderPath
)

$ErrorActionPreference = "Stop"
$installDir = (Resolve-Path -LiteralPath $InstallDir).Path
$installer = (Resolve-Path -LiteralPath $InstallerPath).Path
$lockHolder = (Resolve-Path -LiteralPath $LockHolderPath).Path
$dllPath = Join-Path $installDir "SubornoIME.dll"
$appPath = Join-Path $installDir "Suborno.exe"
$clsid = "{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
$inprocPath = "Registry::HKEY_CLASSES_ROOT\CLSID\$clsid\InProcServer32"
$pendingOperationsKey = "Registry::HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\Session Manager"
$upgradeLog = Join-Path $env:RUNNER_TEMP "suborno-upgrade-locked-dll.log"
$lockProcess = $null
$dictionaryStream = $null
$dictionaryPath = $null

# Regression (PC screenshot 2026-12-25): upgrading over an existing
# install blocked with "Suborno is still being used by one or more
# applications... Setup cannot continue" because the TSF DLL stayed
# mapped in other applications, even with the host not running. The
# upgrade must rename the old binaries aside and finish without
# closing, or asking the user to close, any application. Settings and
# learned words must survive.
try {
  foreach ($requiredPath in @($installer, $dllPath, $appPath, $lockHolder)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
      throw "Required locked-upgrade test file is missing: $requiredPath"
    }
  }

  # Seed a settings marker that must survive the upgrade untouched.
  $settingsKey = "HKCU:\Software\Suborno"
  if (-not (Test-Path -LiteralPath $settingsKey)) {
    [void](New-Item -Path $settingsKey -Force)
  }
  Set-ItemProperty -LiteralPath $settingsKey -Name "UpgradeLockTestMarker" -Value 4242

  # Hold a real LoadLibrary reference to the installed TSF DLL. The
  # lock-holder refuses shutdown, like Explorer or a text app that
  # keeps the DLL mapped.
  $lockArguments = '"' + $dllPath + '" --refuse-shutdown'
  $lockProcess = Start-Process -FilePath $lockHolder -ArgumentList $lockArguments -PassThru
  $startupDeadline = [DateTime]::UtcNow.AddSeconds(15)
  do {
    Start-Sleep -Milliseconds 100
    $lockProcess.Refresh()
  } while (-not $lockProcess.HasExited -and
           $lockProcess.MainWindowHandle -eq [IntPtr]::Zero -and
           [DateTime]::UtcNow -lt $startupDeadline)

  if ($lockProcess.HasExited -or $lockProcess.MainWindowHandle -eq [IntPtr]::Zero) {
    throw "The TSF DLL GUI lock-holder did not create a live top-level window."
  }
  Write-Host "[INFO] TSF DLL is held by GUI lock-holder PID $($lockProcess.Id); running upgrade installer over the existing install."

  # Also hold the dictionary file the way a typing process maps it
  # (read sharing only, no write sharing): Inno overwriting a mapped
  # asset must not block the upgrade either.
  $dictionaryPath = Join-Path $installDir "assets\dictionaries\autocorrect.sbd"
  if (Test-Path -LiteralPath $dictionaryPath) {
    $dictionaryStream = [IO.File]::Open($dictionaryPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read -bor [IO.FileShare]::Delete)
    Write-Host "[INFO] Dictionary asset held with read-only sharing: $dictionaryPath"
  }

  $upgradeArguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /DIR="' + $installDir + '" /LOG="' + $upgradeLog + '"'
  $upgrade = Start-Process -FilePath $installer -ArgumentList $upgradeArguments -Wait -PassThru
  $logText = ""
  if (Test-Path -LiteralPath $upgradeLog) {
    $logText = Get-Content -LiteralPath $upgradeLog -Raw
    Get-Content -LiteralPath $upgradeLog -Tail 120
  }
  if ($upgrade.ExitCode -ne 0) {
    throw "Upgrade installer blocked/failed while the TSF DLL was held (exit $($upgrade.ExitCode))."
  }
  if ($logText -match "still being used") {
    throw "Upgrade log contains the scary still-being-used block message."
  }

  $lockProcess.Refresh()
  if ($lockProcess.HasExited) {
    throw "Upgrade terminated the TSF DLL lock-holder; user applications must remain open."
  }

  foreach ($file in @("Suborno.exe", "SubornoIME.dll", "SubornoTsfCleanup.exe")) {
    if (-not (Test-Path -LiteralPath (Join-Path $installDir $file))) {
      throw "Upgraded installation is missing $file"
    }
  }
  if (-not (Test-Path -LiteralPath $inprocPath)) {
    throw "COM InProcServer32 missing after locked-DLL upgrade."
  }
  if ((Get-Item -Path $inprocPath).GetValue("") -ine $dllPath) {
    throw "COM InProcServer32 does not point to the upgraded DLL path."
  }

  $marker = (Get-ItemProperty -LiteralPath $settingsKey -Name "UpgradeLockTestMarker").UpgradeLockTestMarker
  if ($marker -ne 4242) {
    throw "Settings marker did not survive upgrade (found $marker)."
  }
  Remove-ItemProperty -LiteralPath $settingsKey -Name "UpgradeLockTestMarker" -ErrorAction SilentlyContinue

  # Only unique renamed names may be queued for restart deletion;
  # never the original DLL/exe names a later install reuses.
  $pending = Get-ItemProperty -LiteralPath $pendingOperationsKey -Name "PendingFileRenameOperations" -ErrorAction SilentlyContinue
  $pendingEntries = if ($pending) { @($pending.PendingFileRenameOperations) } else { @() }
  $queuedDeleteSources = @()
  for ($i = 0; $i -lt $pendingEntries.Count; $i += 2) {
    $source = $pendingEntries[$i]
    $destination = if ($i + 1 -lt $pendingEntries.Count) { $pendingEntries[$i + 1] } else { "" }
    if ($source -and [string]::IsNullOrEmpty($destination)) {
      $queuedDeleteSources += $source.Replace("\??\", "")
    }
  }
  foreach ($original in @($dllPath, $appPath, (Join-Path $installDir "SubornoTsfCleanup.exe"), $dictionaryPath)) {
    if ($queuedDeleteSources -contains $original) {
      throw "Original binary name is queued in PendingFileRenameOperations: $original"
    }
  }

  Write-Host "[PASS] Upgrade completed while the TSF DLL was still mapped; no block, no close-applications message."
  Write-Host "[PASS] Lock-holder remained alive; no user application was terminated."
  Write-Host "[PASS] New Suborno.exe/SubornoIME.dll installed under original names; COM registration points at the upgraded DLL."
  Write-Host "[PASS] Settings marker survived the upgrade."
}
catch {
  Write-Error $_
  exit 1
}
finally {
  if ($null -ne $dictionaryStream) { $dictionaryStream.Dispose() }
  if ($null -ne $lockProcess) {
    $lockProcess.Refresh()
    if (-not $lockProcess.HasExited) {
      [void]$lockProcess.CloseMainWindow()
      if (-not $lockProcess.WaitForExit(10000)) {
        Stop-Process -Id $lockProcess.Id -Force -ErrorAction SilentlyContinue
        [void]$lockProcess.WaitForExit(5000)
      }
    }
    $lockProcess.Dispose()
  }
}
