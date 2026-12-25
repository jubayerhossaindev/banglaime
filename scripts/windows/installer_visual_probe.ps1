<#
.SYNOPSIS
  Visual-regression probe for the custom native installer.

.DESCRIPTION
  Renders all six reference screens (welcome, features, installing,
  update, done, uninstall) to PNG through the installer's own
  --screenshot mode and asserts each file exists, is a real PNG, and
  has the reference window size. The PNGs are uploaded as CI
  artifacts and compared against the approved baseline
  (SSIM >= 0.99, pixel diff <= 1%); this probe never installs
  anything and never weakens that gate.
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

$screens = @('welcome', 'features', 'installing', 'update', 'done', 'uninstall')
foreach ($screen in $screens) {
    $png = Join-Path $ArtifactDirectory "installer-$screen.png"
    $proc = Start-Process -FilePath $InstallerPath `
        -ArgumentList "--screen=$screen", "--screenshot=$png" -Wait -PassThru
    if ($proc.ExitCode -ne 0) {
        throw "installer screenshot '$screen' exited $($proc.ExitCode)"
    }
    if (-not (Test-Path $png)) {
        throw "installer screenshot '$screen' was not written"
    }
    $image = [System.Drawing.Image]::FromFile($png)
    try {
        Write-Host "[installer-visual] $screen $($image.Width)x$($image.Height)"
        if ($image.Width -ne 880 -or $image.Height -ne 620) {
            throw "installer screenshot '$screen' size $($image.Width)x$($image.Height), want 880x620"
        }
    }
    finally {
        $image.Dispose()
    }
}
Write-Host "[installer-visual] PASS: 6/6 reference screens rendered"
