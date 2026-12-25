# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Visual-regression probe for the custom native installer.

.DESCRIPTION
  Renders all seven reference screens (welcome, features, installing,
  update, done, uninstall, update-notification) to PNG through the installer's own
  --screenshot mode in Light/Dark/Green and asserts each file
  exists, is a real PNG, has the reference window size, and is not
  blank. The PNGs are uploaded as CI artifacts for baseline/SSIM
  comparison; this probe itself does not claim same-to-same PASS
  and never installs anything.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$InstallerPath,
    [Parameter(Mandatory = $true)]
    [string]$ArtifactDirectory
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path $InstallerPath)) {
    throw "Native installer not found: $InstallerPath"
}
New-Item -ItemType Directory -Force -Path $ArtifactDirectory | Out-Null
Add-Type -AssemblyName System.Drawing

$screens = @('welcome', 'features', 'installing', 'update', 'done', 'uninstall', 'update-notification')
$themes = @('light', 'dark', 'green')
foreach ($theme in $themes) {
foreach ($screen in $screens) {
    $png = Join-Path $ArtifactDirectory "installer-$theme-$screen.png"
    $proc = Start-Process -FilePath $InstallerPath `
        -ArgumentList "--theme=$theme", "--screen=$screen", "--screenshot=$png" -Wait -PassThru
    if ($proc.ExitCode -ne 0) {
        throw "installer screenshot '$screen' exited $($proc.ExitCode)"
    }
    if (-not (Test-Path $png)) {
        throw "installer screenshot '$screen' was not written"
    }
    $bitmap = [System.Drawing.Bitmap]::FromFile($png)
    try {
        Write-Host "[installer-visual] $theme/$screen $($bitmap.Width)x$($bitmap.Height)"
        if ($bitmap.Width -ne 760 -or $bitmap.Height -ne 800) {
            throw "installer screenshot '$theme/$screen' size $($bitmap.Width)x$($bitmap.Height), want 760x800 (Figma installer window)"
        }
        $samples = @(
            $bitmap.GetPixel(20, 20).ToArgb(),
            $bitmap.GetPixel(440, 310).ToArgb(),
            $bitmap.GetPixel(700, 600).ToArgb()
        ) | Select-Object -Unique
        if ($samples.Count -lt 2) {
            throw "installer screenshot '$theme/$screen' appears blank"
        }
    }
    finally {
        $bitmap.Dispose()
    }
}
}
Write-Host "[installer-visual] PASS: 21/21 reference screens rendered (3 themes x 7 screens); baseline SSIM is a separate gate"
