# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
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
$uninstallPath = "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}"
$clsidPath = "CLSID\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
$profileRegistrationPath = "SOFTWARE\Microsoft\CTF\TIP\{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
# Single-profile contract: only ...E501 is registered (under 0x0845); the
# legacy per-layout GUIDs ...E502-...E505 must be absent after install
# (upgrade cleanup) and after uninstall.
$subornoProfileGuid = "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}"
$legacyProfileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)
$subornoProfileGuids = @($subornoProfileGuid) + $legacyProfileGuids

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
function Invoke-InstallWithoutPrerequisiteCase([string]$caseName) {
  $installDir = Join-Path $env:ProgramFiles "Suborno no-prerequisite test $caseName"
  $logPath = Join-Path $env:RUNNER_TEMP "suborno-no-prerequisite-$caseName.log"
  $uninstallLogPath = Join-Path $env:RUNNER_TEMP "suborno-no-prerequisite-$caseName-uninstall.log"
  if (Test-Path -LiteralPath $installDir) { Remove-Item -LiteralPath $installDir -Recurse -Force }
  if (Test-Path -LiteralPath $logPath) { Remove-Item -LiteralPath $logPath -Force }
  if (Test-Path -LiteralPath $uninstallLogPath) { Remove-Item -LiteralPath $uninstallLogPath -Force }

  $arguments = '--silent --suppress-message-boxes --install-dir="' +
               $installDir + '" /LOG="' + $logPath + '"'
  $process = Start-Process -FilePath $installer -ArgumentList $arguments -Wait -PassThru
  if ($process.ExitCode -ne 0) {
    if (Test-Path -LiteralPath $logPath) { Get-Content -LiteralPath $logPath }
    # Evidence for the provision failure stage: the product records its
    # default-TIP step code and the provision HRESULT in HKCU; without
    # these the installer log only shows exit 1.
    foreach ($diagName in @("DefaultTipLastResult", "ProvisionInputLastHr",
                            "DefaultTipConfigured", "ChangeLanguageLastHr",
                            "ChangeLanguageAfter", "ActivateProfileLastHr",
                            "ActivateAttempt1Hr", "ActivateAttempt2Hr",
                            "ActivateAttempt3Hr", "ActivateAttempt4Hr")) {
      $diag = Get-RegistryValueState "Software\Suborno" $diagName
      Write-Host "[DIAG] $diagName exists=$($diag.Exists) value=$($diag.Value)"
    }
    $override = Get-RegistryValueState $profilePath "InputMethodOverride"
    Write-Host "[DIAG] InputMethodOverride exists=$($override.Exists) value=$($override.Value)"
    foreach ($lang in @(Get-WinUserLanguageList)) {
      Write-Host "[DIAG] language $($lang.LanguageTag) tips=$(@($lang.InputMethodTips) -join ',')"
    }
    throw "$caseName installer run failed (exit=$($process.ExitCode)); installation must not require en-US or the standard US keyboard."
  }
  $log = Get-Content -LiteralPath $logPath -Raw
  if ($log -notmatch [regex]::Escape("No Windows language prerequisite")) {
    throw "$caseName installer log did not record the no-prerequisite note."
  }

  # The single Suborno TSF profile must be registered under 0x0845 even
  # though the user language list has no en-US entry / standard US
  # keyboard, and no legacy per-layout profile may remain.
  $profileBasePath = "$profileRegistrationPath\LanguageProfile\0x00000845"
  $profileKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
    "$profileBasePath\$subornoProfileGuid", $false)
  if (-not $profileKey) {
    throw "$caseName did not register the single Suborno TSF profile $subornoProfileGuid."
  }
  $profileKey.Dispose()
  foreach ($legacyGuid in $legacyProfileGuids) {
    $legacyKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
      "$profileBasePath\$legacyGuid", $false)
    if ($legacyKey) {
      $legacyKey.Dispose()
      throw "$caseName left legacy per-layout TSF profile $legacyGuid registered; upgrade cleanup failed."
    }
  }

  # Record (do not fail on) the language list: Setup must not modify it, but
  # Windows TSF profile enablement behaviour is reported for evidence.
  $languagesAfter = @(Get-WinUserLanguageList | ForEach-Object { [string]$_.LanguageTag })
  Write-Host "[INFO] ${caseName}: user languages after install: $($languagesAfter -join ', ')"

  $uninstaller = Join-Path $installDir "SubornoUninstall.exe"
  if (-not (Test-Path -LiteralPath $uninstaller)) {
    throw "$caseName uninstaller was not created: $uninstaller"
  }
  $uninstallArguments = '--uninstall --silent --suppress-message-boxes --log="' + $uninstallLogPath + '"'
  $uninstallProcess = Start-Process -FilePath $uninstaller -ArgumentList $uninstallArguments -Wait -PassThru
  if ($uninstallProcess.ExitCode -ne 0) {
    if (Test-Path -LiteralPath $uninstallLogPath) { Get-Content -LiteralPath $uninstallLogPath }
    throw "$caseName uninstall failed (exit=$($uninstallProcess.ExitCode))."
  }
  foreach ($profileGuid in $subornoProfileGuids) {
    $profileKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
      "$profileBasePath\$profileGuid", $false)
    if ($profileKey) {
      $profileKey.Dispose()
      throw "$caseName uninstall left Suborno TSF profile $profileGuid registered."
    }
  }
  Write-Host "[PASS] ${caseName}: installer succeeded without the en-US prerequisite, single profile registered under 0x0845 with legacy GUIDs absent, uninstall removed it."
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
  throw "CI runner must start with English (United States) configured before no-prerequisite tests."
}
if (@($originalEnglish.InputMethodTips) -notcontains $tipName) {
  throw "CI runner must start with standard US keyboard TIP $tipName before no-prerequisite tests."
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

  Invoke-InstallWithoutPrerequisiteCase "missing-en-us"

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

  Invoke-InstallWithoutPrerequisiteCase "missing-us-keyboard"

  Write-Host "[PASS] Installation succeeded in both no-en-US-prerequisite cases and uninstall cleaned up."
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
