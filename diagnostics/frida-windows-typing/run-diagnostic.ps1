# SPDX-License-Identifier: GPL-3.0-or-later
# Diagnostic only (CI runner): frida-server on localhost + Python client.
# Spawns Notepad and WordPad under Frida, types "ami ", logs everything.
# Never shipped in the product; server is stopped in finally.
[CmdletBinding()]
param(
    [string]$LogDir = "frida-diag-logs",
    [string]$Token = "suborno-diag-ci",
    [int]$Port = 27042
)
$ErrorActionPreference = "Continue"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

function Write-Log($msg) {
    $line = "[FRIDA-DIAG] $(Get-Date -Format o) $msg"
    Write-Host $line
    Add-Content -Path (Join-Path $LogDir "runner.log") -Value $line
}

# --- frida python package + matching frida-server binary ---
python -m pip install --quiet frida
$version = (python -c "import frida; print(frida.__version__)").Trim()
Write-Log "frida python version: $version"
$serverExe = Join-Path $env:RUNNER_TEMP "frida-server.exe"
if (-not (Test-Path $serverExe)) {
    $url = "https://github.com/frida/frida/releases/download/$version/frida-server-$version-windows-x86_64.exe.xz"
    $xz = Join-Path $env:RUNNER_TEMP "frida-server.exe.xz"
    Write-Log "downloading $url"
    Invoke-WebRequest -Uri $url -OutFile $xz
    python -c "import lzma,sys; open(sys.argv[2],'wb').write(lzma.open(sys.argv[1],'rb').read())" $xz $serverExe
}
Write-Log "frida-server: $serverExe"

$server = Start-Process -FilePath $serverExe -ArgumentList "-l", "127.0.0.1:$Port", "--token", $Token -PassThru -WindowStyle Hidden
try {
    Start-Sleep -Seconds 3
    if ($server.HasExited) { throw "frida-server exited early: $($server.ExitCode)" }
    Write-Log "frida-server pid=$($server.Id) listening 127.0.0.1:$Port"

    # Register + provision Suborno if staged binaries exist.
    $dll = Get-ChildItem -Path "dist\staging-x64" -Filter "Suborno*.dll" -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -notmatch "FailureTest" } | Select-Object -First 1
    if ($dll) {
        Write-Log "registering $($dll.FullName)"
        Start-Process "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList "/s", "`"$($dll.FullName)`"" -Wait
        $activator = "dist\staging-x64\SubornoTsfProfileActivate.exe"
        if (Test-Path $activator) {
            Write-Log "running profile activator"
            & $activator 2>&1 | ForEach-Object { Write-Log "activator: $_" }
        }
    } else {
        Write-Log "WARNING: no staged Suborno DLL found; tracing without registration"
    }
    Get-WinUserLanguageList | ForEach-Object { Write-Log "language: $($_.LanguageTag) tips=$($_.InputMethodTips -join ',')" }
    Write-Log "default override: $((Get-WinDefaultInputMethodOverride).InputMethodTip)"

    $targets = @(
        @{ Name = "notepad"; Exe = "$env:SystemRoot\System32\notepad.exe" },
        @{ Name = "wordpad"; Exe = "$env:ProgramFiles\Windows NT\Accessories\wordpad.exe" }
    )
    Add-Type -AssemblyName System.Windows.Forms
    foreach ($t in $targets) {
        if (-not (Test-Path $t.Exe)) { Write-Log "skip $($t.Name): $($t.Exe) missing"; continue }
        $ready = Join-Path $LogDir "$($t.Name).ready"
        $out = Join-Path $LogDir "$($t.Name).frida.jsonl"
        $err = Join-Path $LogDir "$($t.Name).client.err.log"
        Remove-Item $ready -ErrorAction SilentlyContinue
        Write-Log "starting client for $($t.Name)"
        $client = Start-Process python -ArgumentList @(
            (Join-Path $here "client.py"), "--host", "127.0.0.1:$Port", "--token", $Token,
            "--exe", $t.Exe, "--agent", (Join-Path $here "agent.js"),
            "--ready-file", $ready, "--seconds", "25"
        ) -PassThru -RedirectStandardOutput $out -RedirectStandardError $err -WindowStyle Hidden
        for ($i = 0; $i -lt 40 -and -not (Test-Path $ready); $i++) { Start-Sleep -Milliseconds 500 }
        if (Test-Path $ready) {
            $targetPid = [int](Get-Content $ready)
            Write-Log "$($t.Name) pid=$targetPid; focusing and typing ami"
            Start-Sleep -Seconds 3
            $proc = Get-Process -Id $targetPid -ErrorAction SilentlyContinue
            if ($proc -and $proc.MainWindowHandle -ne 0) {
                [void][System.Windows.Forms.SendKeys]::SendWait("ami ")
            }
            Start-Sleep -Seconds 3
            if ($proc) { $proc | Stop-Process -Force -ErrorAction SilentlyContinue }
        } else {
            Write-Log "WARNING: $($t.Name) client never became ready"
        }
        $client | Wait-Process -Timeout 40 -ErrorAction SilentlyContinue
        if (Test-Path $out) { Get-Content $out | ForEach-Object { Write-Host "[$($t.Name)] $_" } }
        if (Test-Path $err) { Get-Content $err | ForEach-Object { Write-Host "[$($t.Name)-err] $_" } }
    }
}
finally {
    if ($server -and -not $server.HasExited) {
        Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue
        Write-Log "frida-server stopped"
    }
}
Write-Log "diagnostic complete (logs in $LogDir)"
