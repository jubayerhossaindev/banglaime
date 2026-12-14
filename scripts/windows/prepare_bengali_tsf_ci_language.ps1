# Windows CI-only fixture for BornoTSF's Bengali (Bangladesh) TSF profile.
# This temporarily adds bn-BD and its built-in Bangla keyboard input locale to
# the disposable runner's user language list. It does not install a language
# pack or change the Windows display language. Restore runs in an always() step.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("Prepare", "Restore")]
    [string]$Mode
)

$ErrorActionPreference = "Stop"
$statePath = Join-Path $env:RUNNER_TEMP "suborno-original-user-language-list.json"
$banglaInputTip = "0845:00000445"

function Save-UserLanguageList {
    # Preserve the original snapshot if a repeated Prepare is requested.
    if (Test-Path -LiteralPath $statePath) {
        $saved = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
        if (-not $saved.Languages) {
            throw "An existing original-language snapshot is invalid; refusing to overwrite it."
        }
        Write-Host "INFO: preserving the original language-list snapshot from the first Prepare call."
        $current = Get-WinUserLanguageList
        if ($null -eq $current -or $current.Count -eq 0) {
            throw "The Windows runner returned an empty user language list."
        }
        return ,$current
    }

    $current = Get-WinUserLanguageList
    if ($null -eq $current -or $current.Count -eq 0) {
        throw "The Windows runner returned an empty user language list; refusing to overwrite it."
    }

    $snapshot = [System.Collections.Generic.List[object]]::new()
    for ($index = 0; $index -lt $current.Count; $index++) {
        $item = $current[$index]
        $snapshot.Add([pscustomobject]@{
            LanguageTag = [string]$item.LanguageTag
            InputMethodTips = @($item.InputMethodTips | ForEach-Object { [string]$_ })
        })
    }

    if (-not (Get-Command Get-WinDefaultInputMethodOverride -ErrorAction SilentlyContinue)) {
        throw "Get-WinDefaultInputMethodOverride is unavailable; refusing to change the CI input-language fixture without a restorable default."
    }
    $defaultOverride = Get-WinDefaultInputMethodOverride
    $defaultTip = if ($defaultOverride) { [string]$defaultOverride.InputMethodTip } else { $null }
    [pscustomobject]@{
        Languages = @($snapshot.ToArray())
        DefaultInputMethodTip = $defaultTip
    } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $statePath -Encoding utf8
    return ,$current
}

function Restore-UserLanguageList {
    if (-not (Test-Path -LiteralPath $statePath)) {
        Write-Host "INFO: No saved Windows user-language list; restore is not required."
        return
    }

    $savedState = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $snapshot = @($savedState.Languages)
    $defaultInputMethodTip = [string]$savedState.DefaultInputMethodTip
    if ($snapshot.Count -eq 0) {
        throw "Saved Windows user-language list is empty; refusing to write an empty list."
    }

    # Reuse the current WinUserLanguage objects so properties untouched by this
    # fixture (handwriting, spelling, prediction, etc.) retain their values.
    # The fixture only adds bn-BD and its default Bangla input-method tip.
    $restored = Get-WinUserLanguageList
    $savedTags = @($snapshot | ForEach-Object { [string]$_.LanguageTag })

    for ($index = $restored.Count - 1; $index -ge 0; $index--) {
        if ($savedTags -notcontains [string]$restored[$index].LanguageTag) {
            $restored.RemoveAt($index)
        }
    }

    foreach ($saved in $snapshot) {
        $tag = [string]$saved.LanguageTag
        $entry = $restored | Where-Object { $_.LanguageTag -eq $tag } | Select-Object -First 1
        if (-not $entry) {
            $newEntry = New-WinUserLanguageList -Language $tag
            $restored.Add($newEntry[0])
            $entry = $restored | Where-Object { $_.LanguageTag -eq $tag } | Select-Object -First 1
        }
        if (-not $entry) {
            throw "Could not restore saved language entry: $tag"
        }

        $entry.InputMethodTips.Clear()
        foreach ($tip in @($saved.InputMethodTips)) {
            if (-not [string]::IsNullOrWhiteSpace([string]$tip)) {
                $entry.InputMethodTips.Add([string]$tip)
            }
        }
    }

    if ($restored.Count -eq 0) {
        throw "Refusing to restore an empty Windows user language list."
    }

    Set-WinUserLanguageList -LanguageList $restored -Force
    if (-not (Get-Command Set-WinDefaultInputMethodOverride -ErrorAction SilentlyContinue)) {
        throw "Set-WinDefaultInputMethodOverride is unavailable; cannot restore the original Windows default input method."
    }
    if (-not [string]::IsNullOrWhiteSpace($defaultInputMethodTip)) {
        Set-WinDefaultInputMethodOverride -InputTip $defaultInputMethodTip
    } else {
        Set-WinDefaultInputMethodOverride
    }
    Remove-Item -LiteralPath $statePath -Force
    Write-Host "PASS: restored the original Windows user language tags, input-method lists and default input method."
}

if ($Mode -eq "Restore") {
    Restore-UserLanguageList
    exit 0
}

$languageList = Save-UserLanguageList
$bangla = $languageList | Where-Object { $_.LanguageTag -eq "bn-BD" } | Select-Object -First 1
if (-not $bangla) {
    $newBangla = New-WinUserLanguageList -Language "bn-BD"
    $languageList.Add($newBangla[0])
    $bangla = $languageList | Where-Object { $_.LanguageTag -eq "bn-BD" } | Select-Object -First 1
}
if (-not $bangla) {
    throw "Could not add a temporary bn-BD user-language entry for the disposable TSF test."
}
if (-not $bangla.InputMethodTips.Contains($banglaInputTip)) {
    $bangla.InputMethodTips.Add($banglaInputTip)
}

Set-WinUserLanguageList -LanguageList $languageList -Force
if (-not (Get-Command Set-WinDefaultInputMethodOverride -ErrorAction SilentlyContinue)) {
    throw "Set-WinDefaultInputMethodOverride is unavailable; refusing to run cross-process TSF E2E without setting the user's default input method."
}
Set-WinDefaultInputMethodOverride -InputTip $banglaInputTip

$verified = @(Get-WinUserLanguageList)
$banglaVerified = $verified | Where-Object { $_.LanguageTag -eq "bn-BD" } | Select-Object -First 1
if (-not $banglaVerified -or -not $banglaVerified.InputMethodTips.Contains($banglaInputTip)) {
    throw "Windows did not retain the temporary bn-BD input locale $banglaInputTip."
}

$defaultVerified = Get-WinDefaultInputMethodOverride
if (-not $defaultVerified -or [string]$defaultVerified.InputMethodTip -ne $banglaInputTip) {
    throw "Windows did not retain the temporary default input method $banglaInputTip."
}

Write-Host "PASS: temporary bn-BD user-language context exists with the built-in Bangla keyboard locale $banglaInputTip."
Write-Host "PASS: the current user's default input method is set to $banglaInputTip for cross-process desktop E2E."
Write-Host "The Suborno TSF registration still uses built-in US 00000409 as its substitute keyboard."
Write-Host "No Windows display-language change or language-pack capability installation was requested."
