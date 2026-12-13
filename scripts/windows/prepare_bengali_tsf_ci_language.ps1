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
    $current = @(Get-WinUserLanguageList)
    if ($current.Count -eq 0) {
        throw "The Windows runner returned an empty user language list; refusing to overwrite it."
    }

    $snapshot = @(
        foreach ($item in $current) {
            [pscustomobject]@{
                LanguageTag = [string]$item.LanguageTag
                InputMethodTips = @($item.InputMethodTips | ForEach-Object { [string]$_ })
            }
        }
    )
    $snapshot | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $statePath -Encoding utf8
    return $current
}

function Restore-UserLanguageList {
    if (-not (Test-Path -LiteralPath $statePath)) {
        Write-Host "INFO: No saved Windows user-language list; restore is not required."
        return
    }

    $snapshot = @(Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json)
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
    Remove-Item -LiteralPath $statePath -Force
    Write-Host "PASS: restored the original Windows user language tags and input-method lists."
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

$verified = @(Get-WinUserLanguageList)
$banglaVerified = $verified | Where-Object { $_.LanguageTag -eq "bn-BD" } | Select-Object -First 1
if (-not $banglaVerified -or -not $banglaVerified.InputMethodTips.Contains($banglaInputTip)) {
    throw "Windows did not retain the temporary bn-BD input locale $banglaInputTip."
}

Write-Host "PASS: temporary bn-BD user-language context exists with the built-in Bangla keyboard locale $banglaInputTip."
Write-Host "The Suborno TSF registration still uses built-in US 00000409 as its substitute keyboard."
Write-Host "No Windows display-language change or language-pack capability installation was requested."
