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
$subornoProfileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)

function Get-RegistryValueState([string]$path, [string]$name) {
  $baseKey = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
    [Microsoft.Win32.RegistryHive]::CurrentUser,
    [Microsoft.Win32.RegistryView]::Registry64)
  $key = $null

  try {
    $key = $baseKey.OpenSubKey($path, $false)
    if ($null -eq $key) {
      return @{ KeyExisted = $false; Exists = $false; Value = $null; Kind = $null }
    }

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
  finally {
    if ($key) { $key.Dispose() }
    $baseKey.Dispose()
  }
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
  # The TSF API may leave an empty parent CLSID/LanguageProfile key after
  # unregistering profiles. Only the five actual registered profile GUID keys
  # represent an installation side effect.
  foreach ($languageId in @("0x00000845", "0x00000409")) {
    $profileBasePath = "$profileRegistrationPath\LanguageProfile\$languageId"
    foreach ($profileGuid in $subornoProfileGuids) {
      $profileKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
        "$profileBasePath\$profileGuid", $false)
      if ($profileKey) {
        $profileKey.Dispose()
        throw "$caseName unexpectedly registered Suborno TSF profile $profileGuid under $languageId."
      }
    }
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
  try {
    Assert-NoInstallationSideEffects $caseName $installDir
  }
  catch {
    Write-Host "[FAIL] Unexpected installer side effects. Full Inno Setup log follows:"
    Get-Content -LiteralPath $logPath
    throw
  }
  Write-Host "[PASS] ${caseName}: installer blocked setup (exit=$($process.ExitCode)); no installation side effects."
}

function Wait-ForLanguageRegistryUpdate {
  $deadline = [DateTime]::UtcNow.AddSeconds(10)
  do {
    Start-Sleep -Milliseconds 500
    $state = Get-RegistryValueState $profilePath "Languages"
    if ($state.Exists -and $state.Kind -eq [Microsoft.Win32.RegistryValueKind]::MultiString) {
      return
    }
  } while ([DateTime]::UtcNow -lt $deadline)

  throw "Windows did not persist the current user's language list to the expected REG_MULTI_SZ registry value."
}

function Assert-EnglishLanguageAbsent {
  $effectiveLanguages = @(Get-WinUserLanguageList | ForEach-Object { [string]$_.LanguageTag })
  $registryState = Get-RegistryValueState $profilePath "Languages"
  if (-not $registryState.Exists -or
      $registryState.Kind -ne [Microsoft.Win32.RegistryValueKind]::MultiString) {
    throw "The user language-list REG_MULTI_SZ value is missing after the test fixture update."
  }

  $registryLanguages = @($registryState.Value | ForEach-Object { [string]$_ })
  if ($effectiveLanguages -icontains "en-US" -or $registryLanguages -icontains "en-US") {
    throw "The missing-en-us fixture did not remove en-US. Effective=[$($effectiveLanguages -join ',')]; Registry=[$($registryLanguages -join ',')]."
  }

  Write-Host "[INFO] en-US is absent from both Windows language list and HKCU registry."
}

function Assert-StandardUsKeyboardAbsent {
  $effectiveEnglish = Get-WinUserLanguageList |
    Where-Object { $_.LanguageTag -ieq "en-US" } |
    Select-Object -First 1

  if ($null -eq $effectiveEnglish) {
    throw "The missing-us-keyboard fixture unexpectedly removed the en-US language itself."
  }

  if (@($effectiveEnglish.InputMethodTips) -contains $tipName) {
    throw "The missing-us-keyboard fixture still exposes standard US keyboard TIP $tipName."
  }

  $tipState = Get-RegistryValueState $tipPath $tipName
  if ($tipState.Exists) {
    throw "The missing-us-keyboard fixture still has HKCU TIP registry value $tipName."
  }

  Write-Host "[INFO] en-US remains configured without standard US keyboard TIP $tipName."
}

$originalLanguageList = Get-WinUserLanguageList
$originalLanguageTags = @($originalLanguageList | ForEach-Object { [string]$_.LanguageTag })
$originalEnglish = $originalLanguageList |
  Where-Object { $_.LanguageTag -ieq "en-US" } |
  Select-Object -First 1

if ($null -eq $originalEnglish) {
  throw "CI runner must start with English (United States) configured before prerequisite negative tests."
}
if (@($originalEnglish.InputMethodTips) -notcontains $tipName) {
  throw "CI runner must start with standard US keyboard TIP $tipName before prerequisite negative tests."
}

Write-Host "[INFO] Original Windows user languages: $($originalLanguageTags -join ', ')"
Write-Host "[INFO] Original en-US input methods: $(@($originalEnglish.InputMethodTips) -join ', ')"

try {
  # Case 1: Remove en-US through the supported Windows language-list API.
  $withoutEnglish = Get-WinUserLanguageList
  $englishIndex = -1
  for ($index = 0; $index -lt $withoutEnglish.Count; $index++) {
    if ($withoutEnglish[$index].LanguageTag -ieq "en-US") {
      $englishIndex = $index
      break
    }
  }
  if ($englishIndex -lt 0) {
    throw "Could not find en-US in the Windows language-list test fixture."
  }
  $withoutEnglish.RemoveAt($englishIndex)
  if ($withoutEnglish.Count -eq 0) {
    $withoutEnglish = New-WinUserLanguageList -Language "en-GB"
  }

  Set-WinUserLanguageList -LanguageList $withoutEnglish -Force
  Wait-ForLanguageRegistryUpdate
  Assert-EnglishLanguageAbsent

  Invoke-BlockedInstallCase "missing-en-us" "Blocked setup: configure English (United States) with the standard US keyboard"

  # Case 2: Keep en-US but replace the standard US keyboard with US-Dvorak.
  # A valid alternate input method remains, while 0409:00000409 is absent.
  $withoutStandardUs = Get-WinUserLanguageList
  if (@($withoutStandardUs | Where-Object { $_.LanguageTag -ieq "en-US" }).Count -eq 0) {
    [void]$withoutStandardUs.Add("en-US")
  }
  $englishLanguage = $withoutStandardUs |
    Where-Object { $_.LanguageTag -ieq "en-US" } |
    Select-Object -First 1

  if ($null -eq $englishLanguage) {
    throw "Could not add en-US for the standard-keyboard negative test."
  }

  $englishLanguage.InputMethodTips.Clear()
  [void]$englishLanguage.InputMethodTips.Add("0409:00010409")
  Set-WinUserLanguageList -LanguageList $withoutStandardUs -Force
  Wait-ForLanguageRegistryUpdate
  Assert-StandardUsKeyboardAbsent

  Invoke-BlockedInstallCase "missing-us-keyboard" "English (United States) standard keyboard TIP 0409:00000409 is not configured"

  Write-Host "[PASS] Both missing-English prerequisite negative cases were rejected without installation side effects."
}
finally {
  # Restore the original Windows language list and all input-method TIPs.
  Set-WinUserLanguageList -LanguageList $originalLanguageList -Force
  Wait-ForLanguageRegistryUpdate

  $restoredLanguageList = Get-WinUserLanguageList
  $restoredLanguageTags = @($restoredLanguageList | ForEach-Object { [string]$_.LanguageTag })
  if (($restoredLanguageTags -join "|") -ne ($originalLanguageTags -join "|")) {
    throw "Failed to restore the original Windows user language list."
  }

  $restoredEnglish = $restoredLanguageList |
    Where-Object { $_.LanguageTag -ieq "en-US" } |
    Select-Object -First 1
  if ($null -eq $restoredEnglish -or
      @($restoredEnglish.InputMethodTips) -notcontains $tipName) {
    throw "Failed to restore the original English (US) keyboard TIP $tipName."
  }

  Write-Host "[PASS] Original Windows user language list and keyboard TIPs were restored."
}
