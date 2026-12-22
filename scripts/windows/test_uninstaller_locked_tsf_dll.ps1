#requires -Version 5.1
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) Jubayer Hossain
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [string]$InstallDir,

  [Parameter(Mandatory = $true)]
  [string]$LockHolderPath
)

$ErrorActionPreference = "Stop"
$installDir = (Resolve-Path -LiteralPath $InstallDir).Path
$lockHolder = (Resolve-Path -LiteralPath $LockHolderPath).Path
$uninstaller = Join-Path $installDir "unins000.exe"
$dllPath = Join-Path $installDir "SubornoTSF-1.0.8.dll"
$appPath = Join-Path $installDir "Suborno.exe"
$clsid = "{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
# Single-profile contract: ...E501 is the only registered profile; the
# legacy per-layout GUIDs ...E502-...E505 must also be gone after uninstall
# (upgrade/uninstall cleanup), so all five GUIDs are checked for absence.
$profileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)
$inprocPath = "Registry::HKEY_CLASSES_ROOT\CLSID\$clsid\InProcServer32"
$profileRoot = "Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\CTF\TIP\$clsid\LanguageProfile\0x00000409"
$pendingOperationsKey = "Registry::HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\Session Manager"
$uninstallLog = Join-Path $env:RUNNER_TEMP "suborno-uninstall-locked-dll.log"
$lockProcess = $null

try {
  foreach ($requiredPath in @($uninstaller, $dllPath, $appPath, $lockHolder)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
      throw "Required locked-uninstall test file is missing: $requiredPath"
    }
  }

  # Hold a real LoadLibrary reference to the installed TSF DLL. The lock-holder
  # refuses shutdown so this test proves the uninstaller does not kill clients.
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
  Write-Host "[INFO] TSF DLL is held by GUI lock-holder PID $($lockProcess.Id)."

  $uninstallArguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="' + $uninstallLog + '"'
  $uninstall = Start-Process -FilePath $uninstaller -ArgumentList $uninstallArguments -Wait -PassThru
  if (Test-Path -LiteralPath $uninstallLog) {
    Get-Content -LiteralPath $uninstallLog -Tail 120
  }
  if ($uninstall.ExitCode -ne 0) {
    throw "Silent uninstall failed while the TSF DLL was held (exit $($uninstall.ExitCode))."
  }

  $lockProcess.Refresh()
  if ($lockProcess.HasExited) {
    throw "Uninstall terminated the TSF DLL lock-holder; unrelated TSF clients must remain open."
  }

  if (Test-Path -LiteralPath $appPath) {
    throw "Suborno.exe remains after successful uninstall: $appPath"
  }
  if (Test-Path -LiteralPath $inprocPath) {
    throw "Uninstall left the Suborno COM InProcServer32 registration."
  }
  foreach ($guid in $profileGuids) {
    if (Test-Path -LiteralPath (Join-Path $profileRoot $guid)) {
      throw "Uninstall left TSF profile registration $guid."
    }
  }

  # BUG-020/028 contract: the helper moves the unregistered, still-mapped
  # DLL out of the install directory to a unique *.dll.delete-<random> name
  # (%TEMP%, or beside the install directory when %TEMP% is on another
  # volume; in place only as a last resort). The original name must be free
  # immediately so Suborno can be reinstalled without a restart, the install
  # directory must hold no DLL leftover, and only the unique renamed name
  # may be queued in PendingFileRenameOperations -- never the original DLL
  # name, which a same-version reinstall would reuse.
  if (Test-Path -LiteralPath $dllPath) {
    throw "The original TSF DLL name still exists after uninstall; reinstall without a restart would collide with it: $dllPath"
  }
  $installLeftovers = @(Get-ChildItem -LiteralPath $installDir -Filter "SubornoTSF*.dll*" -File -ErrorAction SilentlyContinue)
  if ($installLeftovers.Count -ne 0) {
    throw "TSF DLL leftovers remain in the installation directory after uninstall: $($installLeftovers.Name -join ', ')"
  }

  $pending = Get-ItemProperty -LiteralPath $pendingOperationsKey -Name "PendingFileRenameOperations" -ErrorAction SilentlyContinue
  $pendingEntries = if ($pending) { @($pending.PendingFileRenameOperations) } else { @() }
  # Entries are source/destination pairs; an empty destination means delete.
  $queuedDeleteSources = @()
  for ($i = 0; $i -lt $pendingEntries.Count; $i += 2) {
    $source = $pendingEntries[$i]
    $destination = if ($i + 1 -lt $pendingEntries.Count) { $pendingEntries[$i + 1] } else { "" }
    if ($source -and [string]::IsNullOrEmpty($destination)) {
      $queuedDeleteSources += $source.Replace("\??\", "")
    }
  }
  if ($queuedDeleteSources -contains $dllPath) {
    throw "The original DLL name is queued in PendingFileRenameOperations; a reinstall before restart would lose its new DLL."
  }
  $queuedRenamed = @($queuedDeleteSources | Where-Object {
    [IO.Path]::GetFileName($_) -like "SubornoTSF-1.0.8.dll.delete-*"
  })
  if ($queuedRenamed.Count -ne 1) {
    throw "Expected exactly one queued renamed TSF DLL leftover (SubornoTSF-1.0.8.dll.delete-*), found $($queuedRenamed.Count): $($queuedRenamed -join ', ')"
  }
  if (-not (Test-Path -LiteralPath $queuedRenamed[0])) {
    throw "The queued renamed TSF DLL leftover does not exist: $($queuedRenamed[0])"
  }
  Write-Host "[PASS] Renamed leftover is queued outside the installation directory: $($queuedRenamed[0])"

  Write-Host "[PASS] Silent uninstall completed while the TSF DLL was still mapped."
  Write-Host "[PASS] Lock-holder remained alive; no unrelated process was terminated."
  Write-Host "[PASS] COM registration and the single 0x0409 Suborno profile were removed; legacy E502-E505 are absent too."
  Write-Host "[PASS] Original DLL name is free immediately; only the unique renamed leftover is queued for restart deletion, so reinstall needs no restart."
}
catch {
  Write-Error $_
  exit 1
}
finally {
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
