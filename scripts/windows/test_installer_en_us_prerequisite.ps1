#requires -Version 5.1
[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)]
  [string]$InstallerPath
)

$ErrorActionPreference = "Stop"
$installer = (Resolve-Path -LiteralPath $InstallerPath).Path
$profilePath = "Control Panel\International\User Profile"
$tipPath = "$profilePath\en-US"
$tipName = "0409:00000409"
$uninstallPath = "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}_is1"
$clsidPath = "CLSID\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
$profileRegistrationPath = "SOFTWARE\Microsoft\CTF\TIP\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"

function Get-RegistryValueState([string]$path, [string]$name) {
  $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($path, $false)
  if ($null -eq $key) {
    return @{ KeyExisted = $false; Exists = $false; Value = $null; Kind = $null }
  }
  try {
    $exists = $key.GetValueNames() -contains $name
    if (-not $exists) {
      return @{ KeyExisted = $true; Exists = $false; Value = $null; Kind = $null }
    }
    return @{
      KeyExisted = $true
      Exists = $true
      Value = $key.GetValue($name, $null, [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
      Kind = $key.GetValueKind($name)
    }
  }
  finally { $key.Dispose() }
}

function Set-RegistryValue([string]$path, [string]$name, [object]$value,
                           [Microsoft.Win32.RegistryValueKind]$kind) {
  $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($path)
  try { $key.SetValue($name, $value, $kind) }
  finally { $key.Dispose() }
}

function Remove-RegistryValue([string]$path, [string]$name) {
  $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($path, $true)
  if ($null -eq $key) { return }
  try { $key.DeleteValue($name, $false) }
  finally { $key.Dispose() }
}

function Remove-NewEmptyKey([string]$path, [bool]$existedBefore) {
  if ($existedBefore) { return }
  $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($path, $false)
  if ($null -eq $key) { return }
  try { $isEmpty = ($key.ValueCount -eq 0 -and $key.SubKeyCount -eq 0) }
  finally { $key.Dispose() }
  if ($isEmpty) { [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($path, $false) }
}

function Restore-RegistryState {
  if ($script:languagesState.Exists) {
    Set-RegistryValue $profilePath "Languages" $script:languagesState.Value $script:languagesState.Kind
  } else {
    Remove-RegistryValue $profilePath "Languages"
  }
  if ($script:tipState.Exists) {
    Set-RegistryValue $tipPath $tipName $script:tipState.Value $script:tipState.Kind
  } else {
    Remove-RegistryValue $tipPath $tipName
  }
  Remove-NewEmptyKey $tipPath $script:tipState.KeyExisted
  Remove-NewEmptyKey $profilePath $script:languagesState.KeyExisted
}

function Assert-NoInstallationSideEffects([string]$caseName, [string]$installDir) {
  if (Test-Path -LiteralPath $installDir) {
    throw "$caseName unexpectedly created the installation directory: $installDir"
  }
  $uninstallKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($uninstallPath, $false)
  if ($uninstallKey) {
    $uninstallKey.Dispose()
    throw "$caseName unexpectedly wrote the Suborno uninstall registry key."
  }
  $comKey = [Microsoft.Win32.Registry]::ClassesRoot.OpenSubKey($clsidPath, $false)
  if ($comKey) {
    $comKey.Dispose()
    throw "$caseName unexpectedly registered the Suborno COM CLSID."
  }
  $profileKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey($profileRegistrationPath, $false)
  if ($profileKey) {
    $profileKey.Dispose()
    throw "$caseName unexpectedly registered Suborno TSF profiles."
  }
}

function Invoke-BlockedInstallCase([string]$caseName, [string]$expectedLogText) {
  $installDir = Join-Path $env:RUNNER_TEMP "Suborno prerequisite test $caseName"
  $logPath = Join-Path $env:RUNNER_TEMP "suborno-prerequisite-$caseName.log"
  if (Test-Path -LiteralPath $installDir) { Remove-Item -LiteralPath $installDir -Recurse -Force }
  if (Test-Path -LiteralPath $logPath) { Remove-Item -LiteralPath $logPath -Force }

  $arguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /DIR="' +
               $installDir + '" /LOG="' + $logPath + '"'
  $process = Start-Process -FilePath $installer -ArgumentList $arguments -Wait -PassThru
  if ($process.ExitCode -eq 0) {
    throw "$caseName installer run unexpectedly succeeded; missing prerequisite was not enforced."
  }
  if (-not (Test-Path -LiteralPath $logPath)) {
    throw "$caseName installer did not produce its setup log."
  }
  $log = Get-Content -LiteralPath $logPath -Raw
  if ($log -notmatch [regex]::Escape($expectedLogText)) {
    throw "$caseName installer log did not report the expected prerequisite failure."
  }
  Assert-NoInstallationSideEffects $caseName $installDir
  Write-Host "[PASS] ${caseName}: installer blocked setup (exit=$($process.ExitCode)); no installation side effects."
}

$languagesState = Get-RegistryValueState $profilePath "Languages"
$tipState = Get-RegistryValueState $tipPath $tipName
$originalLanguages = @()
if ($languagesState.Exists) {
  $originalLanguages = @($languagesState.Value | ForEach-Object { [string]$_ })
}

try {
  # Case 1: Keep every current language except en-US.
  $withoutEnglish = @($originalLanguages | Where-Object { $_ -ine "en-US" })
  if ($withoutEnglish.Count -eq 0) { $withoutEnglish = @("en-GB") }
  Set-RegistryValue $profilePath "Languages" ([string[]]$withoutEnglish) ([Microsoft.Win32.RegistryValueKind]::MultiString)
  Invoke-BlockedInstallCase "missing-en-us" "Blocked setup: configure English (United States) with the standard US keyboard"

  # Case 2: en-US exists, but the standard US keyboard TIP does not.
  $withEnglish = @($originalLanguages | Where-Object { $_ -ine "en-US" })
  $withEnglish += "en-US"
  Set-RegistryValue $profilePath "Languages" ([string[]]$withEnglish) ([Microsoft.Win32.RegistryValueKind]::MultiString)
  Remove-RegistryValue $tipPath $tipName
  Invoke-BlockedInstallCase "missing-us-keyboard" "English (United States) standard keyboard TIP 0409:00000409 is not configured"

  Write-Host "[PASS] Both missing-English prerequisite negative cases were rejected without installation side effects."
}
finally {
  Restore-RegistryState
}
