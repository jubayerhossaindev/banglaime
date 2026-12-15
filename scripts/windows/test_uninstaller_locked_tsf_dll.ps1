#requires -Version 5.1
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
$profileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)
$inprocPath = "Registry::HKEY_CLASSES_ROOT\CLSID\$clsid\InProcServer32"
$profileRoot = "Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\CTF\TIP\$clsid\LanguageProfile\0x00000409"
$blockedLog = Join-Path $env:RUNNER_TEMP "suborno-uninstall-locked-dll.log"
$lockProcess = $null

try {
  foreach ($requiredPath in @($uninstaller, $dllPath, $appPath, $lockHolder)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
      throw "Required locked-uninstall test file is missing: $requiredPath"
    }
  }

  if (Test-Path -LiteralPath $blockedLog) {
    Remove-Item -LiteralPath $blockedLog -Force
  }

  # This GUI test process holds a real LoadLibrary reference to the installed
  # TSF DLL. It rejects WM_QUERYENDSESSION so a mistaken shutdown request cannot
  # make the test pass by silently closing its own lock-holder.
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

  $uninstallArguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG="' + $blockedLog + '"'
  $blockedAttempt = Start-Process -FilePath $uninstaller -ArgumentList $uninstallArguments -Wait -PassThru
  if (Test-Path -LiteralPath $blockedLog) {
    Get-Content -LiteralPath $blockedLog -Tail 120
  }

  if ($blockedAttempt.ExitCode -eq 0) {
    throw "Silent uninstall succeeded while the TSF DLL was locked; the installer did not fail closed."
  }
  if (-not (Test-Path -LiteralPath $blockedLog)) {
    throw "Blocked uninstall did not create its diagnostic log."
  }
  $blockedLogText = Get-Content -LiteralPath $blockedLog -Raw
  if ($blockedLogText -notmatch "Restart Manager could not release every Suborno TSF DLL") {
    throw "Uninstall failed for an unexpected reason; the expected Restart Manager lock failure was not logged."
  }

  $lockProcess.Refresh()
  if ($lockProcess.HasExited) {
    throw "Silent uninstall closed the GUI lock-holder despite its refusal mode."
  }
  foreach ($requiredPath in @($uninstaller, $dllPath, $appPath)) {
    if (-not (Test-Path -LiteralPath $requiredPath)) {
      throw "Blocked uninstall changed installed files despite the locked TSF DLL: $requiredPath"
    }
  }

  if (-not (Test-Path -LiteralPath $inprocPath)) {
    throw "Blocked uninstall removed the COM InProcServer32 key."
  }
  $registeredDll = (Get-Item -LiteralPath $inprocPath).GetValue("")
  if ($registeredDll -ine $dllPath) {
    throw "Blocked uninstall changed the COM server path: $registeredDll"
  }
  foreach ($guid in $profileGuids) {
    if (-not (Test-Path -LiteralPath (Join-Path $profileRoot $guid))) {
      throw "Blocked uninstall removed TSF profile registration $guid."
    }
  }

  Write-Host "[PASS] Silent uninstall failed closed while the TSF DLL was loaded."
  Write-Host "[PASS] COM registration, all five 0x0409 profiles, installed files and the lock-holder remained intact."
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
