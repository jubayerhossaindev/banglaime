# Windows CI-only fixture for BornoTSF's Bengali (Bangladesh) TSF profile.
# This changes the disposable runner's user language list, not Windows display
# language or installed language-pack capabilities. Restore the snapshot after
# the typing E2E job.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("Prepare", "Restore")]
    [string]$Mode
)

$ErrorActionPreference = "Stop"
$statePath = Join-Path $env:RUNNER_TEMP "suborno-original-user-language-list.json"

function Save-UserLanguageList {
    $current = @(Get-WinUserLanguageList)
    $snapshot = @(
        foreach ($item in $current) {
            [pscustomobject]@{
                LanguageTag = [string]$item.LanguageTag
                InputMethodTips = @($item.InputMethodTips | ForEach-Object { [string]$_ })
                Handwriting = [bool]$item.Handwriting
                Spellchecking = [bool]$item.Spellchecking
                TextPrediction = [bool]$item.TextPrediction
            }
        }
    )
    $snapshot | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $statePath -Encoding utf8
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

    $restored = New-WinUserLanguageList -Language ([string]$snapshot[0].LanguageTag)
    $restored.Clear()

    foreach ($saved in $snapshot) {
        $restored.Add([string]$saved.LanguageTag)
    }

    foreach ($saved in $snapshot) {
        $entry = $restored | Where-Object { $_.LanguageTag -eq [string]$saved.LanguageTag } | Select-Object -First 1
        if (-not $entry) {
            throw "Could not reconstruct saved language entry: $($saved.LanguageTag)"
        }

        $entry.InputMethodTips.Clear()
        foreach ($tip in @($saved.InputMethodTips)) {
            if (-not [string]::IsNullOrWhiteSpace([string]$tip)) {
                $entry.InputMethodTips.Add([string]$tip)
            }
        }
        $entry.Handwriting = [bool]$saved.Handwriting
        $entry.Spellchecking = [bool]$saved.Spellchecking
        $entry.TextPrediction = [bool]$saved.TextPrediction
    }

    Set-WinUserLanguageList -LanguageList $restored -Force
    Remove-Item -LiteralPath $statePath -Force
    Write-Host "PASS: restored the exact pre-test Windows user language tags, input methods and language preferences."
}

if ($Mode -eq "Restore") {
    Restore-UserLanguageList
    exit 0
}

$languageList = Save-UserLanguageList
$bangla = $languageList | Where-Object { $_.LanguageTag -eq "bn-BD" } | Select-Object -First 1
if (-not $bangla) {
    $newBangla = New-WinUserLanguageList -Language "bn-BD"
    $newBangla[0].InputMethodTips.Clear()
    $newBangla[0].InputMethodTips.Add("0845:00000409")
    $languageList.Add($newBangla[0])
} elseif (-not $bangla.InputMethodTips.Contains("0845:00000409")) {
    $bangla.InputMethodTips.Add("0845:00000409")
}

Set-WinUserLanguageList -LanguageList $languageList -Force

$verified = @(Get-WinUserLanguageList)
$banglaVerified = $verified | Where-Object { $_.LanguageTag -eq "bn-BD" } | Select-Object -First 1
if (-not $banglaVerified -or -not $banglaVerified.InputMethodTips.Contains("0845:00000409")) {
    throw "Windows did not retain the temporary bn-BD language entry with the built-in US keyboard tip 0845:00000409."
}

Write-Host "PASS: temporary bn-BD user-language context exists with the built-in US keyboard tip (0845:00000409)."
Write-Host "No Windows display-language change or language-pack capability installation was requested."
