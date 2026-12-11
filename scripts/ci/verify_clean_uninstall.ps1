$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$installerPath = (Resolve-Path "dist\installer\Suborno-Setup-x64.exe").Path
$installDir = Join-Path $env:ProgramFiles "Suborno"
$uninstallLog = Join-Path $env:RUNNER_TEMP "Suborno-Clean-Uninstall.log"
$uninstallCleanupLog = Join-Path $env:TEMP "Suborno-UninstallCleanup.log"

if (-not (Test-Path -LiteralPath $installerPath)) {
  throw "Installer artifact is missing: $installerPath"
}
if (Test-Path -LiteralPath $installDir) {
  throw "Clean-uninstall test requires a fresh Windows runner; pre-existing install found: $installDir"
}

Remove-Item -LiteralPath $uninstallLog -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $uninstallCleanupLog -Force -ErrorAction SilentlyContinue

# Seed current-user data before install. The machine-wide installer must preserve it,
# and the uninstaller must remove it only for the account that owns the install.
$userSettingsKey = "HKCU:\Software\Suborno"
New-Item -Path $userSettingsKey -Force | Out-Null
New-ItemProperty -Path $userSettingsKey -Name "InstallerContextSentinel" -Value "preserve-me" -PropertyType String -Force | Out-Null

$userDataDir = Join-Path $env:APPDATA "Suborno"
New-Item -ItemType Directory -Path $userDataDir -Force | Out-Null
$userFileSentinel = Join-Path $userDataDir "installer-context-sentinel.txt"
[System.IO.File]::WriteAllText($userFileSentinel, "preserve-me")
$userFileSentinelHash = (Get-FileHash -LiteralPath $userFileSentinel -Algorithm SHA256).Hash

$runKeyPath = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run"
New-Item -Path $runKeyPath -Force | Out-Null
New-ItemProperty -Path $runKeyPath -Name "SubornoIME" -Value '"C:\Program Files\Suborno\Suborno.exe" --tray' -PropertyType String -Force | Out-Null

$installProcess = Start-Process -FilePath $installerPath -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-" -PassThru
if (-not $installProcess.WaitForExit(120000)) {
  Stop-Process -Id $installProcess.Id -Force -ErrorAction SilentlyContinue
  throw "Silent installer exceeded the 120-second deadline."
}
if ($installProcess.ExitCode -ne 0) {
  throw "Silent installer failed with exit code $($installProcess.ExitCode)"
}

if (-not (Test-Path -LiteralPath $userFileSentinel) -or
    (Get-FileHash -LiteralPath $userFileSentinel -Algorithm SHA256).Hash -ne $userFileSentinelHash) {
  throw "Machine-wide install changed or deleted the original user's AppData sentinel."
}

foreach ($relativePath in @(
  "Suborno.exe",
  "SubornoTSF.dll",
  "LICENSE.md",
  "assets\dictionaries\ac.json",
  "assets\layouts\bn-khipro.mim",
  "unins000.exe"
)) {
  if (-not (Test-Path -LiteralPath (Join-Path $installDir $relativePath))) {
    throw "Installed file missing: $relativePath"
  }
}

$clsid = "{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
$inprocPath = "Registry::HKEY_CLASSES_ROOT\CLSID\$clsid\InProcServer32"
if (-not (Test-Path -LiteralPath $inprocPath)) {
  throw "COM InProcServer32 registration is missing: $inprocPath"
}
$registeredDll = (Get-Item -LiteralPath $inprocPath).GetValue("")
$expectedDll = Join-Path $installDir "SubornoTSF.dll"
if ($registeredDll -ine $expectedDll) {
  throw "COM server path mismatch. Expected '$expectedDll', found '$registeredDll'"
}

$sentinelAfterInstall = (Get-ItemProperty -LiteralPath $userSettingsKey -Name "InstallerContextSentinel").InstallerContextSentinel
if ($sentinelAfterInstall -ne "preserve-me") {
  throw "Machine-wide install changed the original user's registry settings."
}

$profileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}"
)
$legacyProfileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)
foreach ($profileGuid in $profileGuids) {
  $profilePath = "Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\CTF\TIP\$clsid\LanguageProfile\0x00000409\$profileGuid"
  if (-not (Test-Path -LiteralPath $profilePath)) {
    throw "Suborno TSF LanguageProfile registration is missing: $profilePath"
  }
}
foreach ($profileGuid in $legacyProfileGuids) {
  $legacyProfilePath = "Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\CTF\TIP\$clsid\LanguageProfile\0x00000409\$profileGuid"
  if (Test-Path -LiteralPath $legacyProfilePath) {
    throw "Legacy Suborno layout is still registered as a separate Windows keyboard: $legacyProfilePath"
  }
}

# This job runs on a fresh GitHub-hosted Windows VM and deliberately does not
# activate the TSF profile or launch text clients. The separate runtime job
# exercises real TSF typing. This job validates the actual complete uninstall
# without asking Restart Manager to close the runner's desktop or agent.
# Fail before launching the uninstaller if any process has loaded the TSF DLL.
# This is a hard CI safety boundary: an active DLL client must never be mistaken
# for a clean-uninstall test precondition.
$moduleOwnersOutput = & "$env:WINDIR\System32\tasklist.exe" /m SubornoTSF.dll /fo csv /nh 2>&1
if ($LASTEXITCODE -ne 0) {
  throw "Could not enumerate processes using SubornoTSF.dll before uninstall."
}
$moduleOwners = @(
  $moduleOwnersOutput |
    ConvertFrom-Csv -Header @("ImageName", "ProcessId", "Modules") |
    Where-Object { $_.Modules -match "(?i)SubornoTSF\.dll" }
)
if ($moduleOwners.Count -gt 0) {
  foreach ($owner in $moduleOwners) {
    Write-Host "[BLOCKED-TSF-CLIENT] $($owner.ImageName) PID=$($owner.ProcessId)"
  }
  throw "Clean-uninstall E2E safety gate blocked removal because a process still has SubornoTSF.dll loaded. No uninstall was started."
}

$uninstallerPath = Join-Path $installDir "unins000.exe"
$uninstallerArguments = "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG=$uninstallLog"
$uninstallerProcess = Start-Process -FilePath $uninstallerPath -ArgumentList $uninstallerArguments -PassThru
if (-not $uninstallerProcess.WaitForExit(120000)) {
  Stop-Process -Id $uninstallerProcess.Id -Force -ErrorAction SilentlyContinue
  throw "Silent uninstaller exceeded the 120-second deadline."
}
if ($uninstallerProcess.ExitCode -ne 0) {
  if (Test-Path -LiteralPath $uninstallLog) {
    Get-Content -LiteralPath $uninstallLog -Tail 160
  }
  if (Test-Path -LiteralPath $uninstallCleanupLog) {
    Get-Content -LiteralPath $uninstallCleanupLog -Tail 120
  }
  throw "Silent uninstaller failed with exit code $($uninstallerProcess.ExitCode)"
}

if (Test-Path -LiteralPath $uninstallLog) {
  Write-Host "----- Inno Setup uninstall log (last 160 lines) -----"
  Get-Content -LiteralPath $uninstallLog -Tail 160
  $uninstallLogText = Get-Content -LiteralPath $uninstallLog -Raw
  if ($uninstallLogText -match "CreateProcess failed") {
    throw "Inno Setup could not launch an uninstall helper process."
  }
}
if (Test-Path -LiteralPath $uninstallCleanupLog) {
  Write-Host "----- Suborno uninstall diagnostics -----"
  Get-Content -LiteralPath $uninstallCleanupLog -Tail 120
}

if (Get-Process -Name "Suborno" -ErrorAction SilentlyContinue) {
  throw "Suborno.exe is still running after uninstall."
}

$directoryRemovalDeadline = [DateTime]::UtcNow.AddSeconds(30)
while ((Test-Path -LiteralPath $installDir) -and [DateTime]::UtcNow -lt $directoryRemovalDeadline) {
  Start-Sleep -Milliseconds 250
}

if (Test-Path -LiteralPath $inprocPath) {
  throw "COM InProcServer32 registration was not removed."
}
foreach ($profileGuid in (@($profileGuids) + @($legacyProfileGuids))) {
  $profilePath = "Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\CTF\TIP\$clsid\LanguageProfile\0x00000409\$profileGuid"
  if (Test-Path -LiteralPath $profilePath) {
    throw "Suborno TSF LanguageProfile registration remains after uninstall: $profilePath"
  }
}

$userRegistryRemovalDeadline = [DateTime]::UtcNow.AddSeconds(10)
while ((Test-Path -LiteralPath $userSettingsKey) -and [DateTime]::UtcNow -lt $userRegistryRemovalDeadline) {
  Start-Sleep -Milliseconds 200
}
if (Test-Path -LiteralPath $userSettingsKey) {
  throw "Suborno current-user registry settings were left behind after uninstall."
}

$userDataRemovalDeadline = [DateTime]::UtcNow.AddSeconds(10)
while ((Test-Path -LiteralPath $userDataDir) -and [DateTime]::UtcNow -lt $userDataRemovalDeadline) {
  Start-Sleep -Milliseconds 200
}
if (Test-Path -LiteralPath $userDataDir) {
  Get-ChildItem -LiteralPath $userDataDir -Force -Recurse -ErrorAction Continue | ForEach-Object {
    Write-Host "[LEFTOVER-APPDATA] $($_.FullName)"
  }
  throw "Suborno AppData or learned data was left behind after uninstall."
}

$runRegistryKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("Software\Microsoft\Windows\CurrentVersion\Run", $false)
$remainingStartupValue = $null
if ($null -ne $runRegistryKey) {
  try {
    $remainingStartupValue = $runRegistryKey.GetValue("SubornoIME", $null)
  } finally {
    $runRegistryKey.Dispose()
  }
}
if ($null -ne $remainingStartupValue) {
  throw "Suborno startup registry value was left behind after uninstall."
}

if (Test-Path -LiteralPath $installDir) {
  Get-ChildItem -LiteralPath $installDir -Force -Recurse -ErrorAction Continue | ForEach-Object {
    if ($_.PSIsContainer) {
      Write-Host "[LEFTOVER-DIR] $($_.FullName)"
    } else {
      Write-Host "[LEFTOVER-FILE] $($_.FullName) ($($_.Length) bytes)"
    }
  }
  if (Test-Path -LiteralPath $uninstallLog) {
    Get-Content -LiteralPath $uninstallLog -Tail 120
  }
  throw "Suborno installation directory was not completely removed."
}

$sessionManagerKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey("SYSTEM\CurrentControlSet\Control\Session Manager", $false)
if ($null -ne $sessionManagerKey) {
  try {
    $pendingOperations = $sessionManagerKey.GetValue("PendingFileRenameOperations", @())
    foreach ($pendingOperation in $pendingOperations) {
      if ($pendingOperation -like "*\Suborno\*") {
        throw "Uninstall queued a deferred reboot file operation instead of removing all Suborno files: $pendingOperation"
      }
    }
  } finally {
    $sessionManagerKey.Dispose()
  }
}

Write-Host "[PASS] Suborno files, TSF/COM registration, HKCU settings, AppData, startup entry and reboot-pending operations were completely removed."
