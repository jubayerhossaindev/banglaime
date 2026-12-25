# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
param(
  [Parameter(Mandatory = $true)]
  [ValidateSet("Start", "Record", "Checkpoint", "Stop")]
  [string]$Action,
  [Parameter(Mandatory = $true)][string]$EvidenceDirectory,
  [Parameter(Mandatory = $false)][string]$Label = "human-typing",
  [Parameter(Mandatory = $false)][double]$FrameRate = 5.0,
  [Parameter(Mandatory = $false)][string]$FfmpegExe = "",
  [Parameter(Mandatory = $false)][string]$FfprobeExe = ""
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$script:EvidenceDirectory = [IO.Path]::GetFullPath($EvidenceDirectory)
$script:ScreenshotsDirectory = Join-Path $script:EvidenceDirectory "screenshots"
$script:EventsPath = Join-Path $script:EvidenceDirectory "events.jsonl"
$script:StatePath = Join-Path $script:EvidenceDirectory "recorder-state.json"
$script:ReadyPath = Join-Path $script:EvidenceDirectory "recorder.ready"
$script:StopPath = Join-Path $script:EvidenceDirectory "recorder.stop"
$script:RecorderStdoutPath = Join-Path $script:EvidenceDirectory "recorder.stdout.log"
$script:RecorderStderrPath = Join-Path $script:EvidenceDirectory "recorder.stderr.log"
$script:VideoPath = Join-Path $script:EvidenceDirectory "human-install-to-typing.mp4"
$script:RawVideoPath = Join-Path $script:EvidenceDirectory "human-install-to-typing.mkv"
$script:FfmpegLogPath = Join-Path $script:EvidenceDirectory "ffmpeg-record.log"
$script:ManifestPath = Join-Path $script:EvidenceDirectory "evidence-manifest.json"

function Get-SafeLabel([string]$Value) {
  $safe = $Value -replace '[^A-Za-z0-9]+', '-'
  $safe = $safe.Trim('-')
  if ([string]::IsNullOrWhiteSpace($safe)) { return "checkpoint" }
  return $safe
}

function Write-EvidenceEvent([string]$EventName, [string]$Detail) {
  New-Item -ItemType Directory -Path $script:EvidenceDirectory -Force | Out-Null
  $entry = [ordered]@{
    timestampUtc = [DateTime]::UtcNow.ToString("o")
    event = $EventName
    label = $Label
    detail = $Detail
    githubSha = $env:GITHUB_SHA
    githubRunId = $env:GITHUB_RUN_ID
    githubJob = $env:GITHUB_JOB
  }
  $line = ($entry | ConvertTo-Json -Compress) + [Environment]::NewLine
  [IO.File]::AppendAllText($script:EventsPath, $line, [Text.UTF8Encoding]::new($false))
  Write-Host "[HUMAN-EVIDENCE] $EventName $Detail"
}

function Show-EvidenceDiagnostics([string]$Reason) {
  # A missing recorder state must never mask why recording failed:
  # dump the evidence directory and every log tail into the job log
  # so the real Start/Record error is visible without downloading
  # the artifact first.
  Write-Host "[HUMAN-EVIDENCE] DIAGNOSTICS: $Reason"
  if (Test-Path -LiteralPath $script:EvidenceDirectory) {
    Get-ChildItem -LiteralPath $script:EvidenceDirectory -Recurse `
      -ErrorAction SilentlyContinue | ForEach-Object {
        Write-Host "[HUMAN-EVIDENCE] file $($_.FullName) bytes=$($_.Length)"
      }
  } else {
    Write-Host "[HUMAN-EVIDENCE] evidence directory does not exist: $script:EvidenceDirectory"
  }
  foreach ($log in @($script:EventsPath, $script:RecorderStdoutPath,
      $script:RecorderStderrPath, $script:FfmpegLogPath)) {
    if (Test-Path -LiteralPath $log) {
      Write-Host "[HUMAN-EVIDENCE] ----- tail of $log -----"
      Get-Content -LiteralPath $log -Tail 60 -ErrorAction SilentlyContinue |
        ForEach-Object { Write-Host "[HUMAN-EVIDENCE] $_" }
    }
  }
}

function Get-Sha256Hex([string]$Path) {
  $stream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read,
    [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
  try {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
      return ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace("-", "")
    } finally {
      $sha.Dispose()
    }
  } finally {
    $stream.Dispose()
  }
}

function Invoke-NativeTool {
  # Windows PowerShell 5.1 turns a native command's stderr into
  # ErrorRecords; with $ErrorActionPreference = "Stop" the first
  # stderr line (FFmpeg prints its banner/input info to stderr even
  # on success) throws a terminating NativeCommandError /
  # RemoteException before $LASTEXITCODE can be checked, even when
  # stderr is redirected to a file. Run the tool through
  # System.Diagnostics.Process instead so stderr is captured as
  # plain text, and let the caller judge the real exit code.
  param(
    [Parameter(Mandatory = $true)][string]$FilePath,
    [Parameter(Mandatory = $true)][string[]]$Arguments,
    [Parameter(Mandatory = $false)][string]$StderrPath = "",
    [Parameter(Mandatory = $false)][switch]$AppendStderr
  )
  $quoted = @($Arguments | ForEach-Object {
      if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
    })
  $startInfo = New-Object System.Diagnostics.ProcessStartInfo
  $startInfo.FileName = $FilePath
  $startInfo.Arguments = $quoted -join " "
  $startInfo.UseShellExecute = $false
  $startInfo.CreateNoWindow = $true
  $startInfo.RedirectStandardOutput = $true
  $startInfo.RedirectStandardError = $true
  $process = New-Object System.Diagnostics.Process
  $process.StartInfo = $startInfo
  try {
    if (-not $process.Start()) { throw "Failed to start native tool: $FilePath" }
    # Read both streams asynchronously so a full pipe buffer cannot
    # deadlock the child while we wait for it to exit.
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    $process.WaitForExit()
    $stdout = $stdoutTask.Result
    $stderr = $stderrTask.Result
    if (-not [string]::IsNullOrWhiteSpace($StderrPath)) {
      if ($AppendStderr) {
        [IO.File]::AppendAllText($StderrPath, $stderr, [Text.UTF8Encoding]::new($false))
      } else {
        [IO.File]::WriteAllText($StderrPath, $stderr, [Text.UTF8Encoding]::new($false))
      }
    }
    return [ordered]@{ exitCode = $process.ExitCode; stdout = $stdout }
  } finally {
    $process.Dispose()
  }
}

function New-DesktopBitmap {
  $screen = [System.Windows.Forms.SystemInformation]::VirtualScreen
  if ($screen.Width -le 0 -or $screen.Height -le 0) {
    throw "Human evidence: virtual screen has invalid size $($screen.Width)x$($screen.Height)."
  }
  $bitmap = New-Object System.Drawing.Bitmap($screen.Width, $screen.Height)
  try {
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    try {
      $graphics.CopyFromScreen($screen.Left, $screen.Top, 0, 0, $bitmap.Size)
    } finally {
      $graphics.Dispose()
    }
    return $bitmap
  } catch {
    $bitmap.Dispose()
    throw
  }
}

function Save-CheckpointScreenshot([string]$CheckpointLabel) {
  New-Item -ItemType Directory -Path $script:ScreenshotsDirectory -Force | Out-Null
  $existing = @(Get-ChildItem -LiteralPath $script:ScreenshotsDirectory -Filter "*.png" `
      -ErrorAction SilentlyContinue)
  # [Math]::Floor returns [double]; the D2 format specifier requires an
  # integral type, so cast before formatting or PowerShell throws
  # "Format specifier was invalid" and the recorder never starts.
  $sequence = [int]([Math]::Floor($existing.Count / 2) + 1)
  $prefix = "{0:D2}-{1}" -f $sequence, (Get-SafeLabel $CheckpointLabel)
  $fullPath = Join-Path $script:ScreenshotsDirectory ($prefix + "-full.png")
  $taskbarPath = Join-Path $script:ScreenshotsDirectory ($prefix + "-taskbar.png")
  $bitmap = New-DesktopBitmap
  try {
    $bitmap.Save($fullPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $cropHeight = [Math]::Min(64, $bitmap.Height)
    # Precompute: in a New-Object argument list the comma operator binds
    # tighter than '-', so "Rectangle(0, $bitmap.Height - $cropHeight, ...)"
    # parses as "(0, $bitmap.Height) - $cropHeight" and throws
    # "[System.Object[]] does not contain a method named 'op_Subtraction'".
    $cropTop = $bitmap.Height - $cropHeight
    $crop = $bitmap.Clone(
      (New-Object System.Drawing.Rectangle(0, $cropTop,
        $bitmap.Width, $cropHeight)),
      $bitmap.PixelFormat)
    try {
      $crop.Save($taskbarPath, [System.Drawing.Imaging.ImageFormat]::Png)
    } finally {
      $crop.Dispose()
    }
  } finally {
    $bitmap.Dispose()
  }
  foreach ($path in @($fullPath, $taskbarPath)) {
    # Header-only check: reading whole PNGs back just to verify the magic
    # bytes wasted runner I/O; length plus signature is the same assertion.
    $stream = [IO.File]::OpenRead($path)
    try {
      $header = New-Object byte[] 8
      $read = $stream.Read($header, 0, 8)
      if ($stream.Length -lt 1024 -or $read -ne 8 -or $header[0] -ne 0x89 -or
          $header[1] -ne 0x50 -or $header[2] -ne 0x4E -or $header[3] -ne 0x47) {
        throw "Human evidence screenshot is missing or not a valid PNG: $path"
      }
    } finally {
      $stream.Dispose()
    }
  }
  Write-EvidenceEvent "checkpoint" "$CheckpointLabel full=$fullPath taskbar=$taskbarPath"
}

function Resolve-Ffmpeg {
  # Prefer an explicit path, then a runner-installed FFmpeg, then the
  # cached BtbN build, and only download as a last resort. The download
  # is SHA-256 verified against the release checksums before use.
  $cacheDir = $env:SUBORNO_FFMPEG_CACHE_DIR
  if ([string]::IsNullOrWhiteSpace($cacheDir)) {
    $cacheDir = Join-Path $script:EvidenceDirectory "ffmpeg-cache"
  }
  $candidates = @()
  if (-not [string]::IsNullOrWhiteSpace($FfmpegExe)) { $candidates += $FfmpegExe }
  if (-not [string]::IsNullOrWhiteSpace($env:FFMPEG_EXE)) {
    $candidates += $env:FFMPEG_EXE
  }
  $existing = Get-Command ffmpeg -ErrorAction SilentlyContinue
  if ($existing) { $candidates += $existing.Source }
  if (Test-Path -LiteralPath $cacheDir) {
    $cached = Get-ChildItem -LiteralPath $cacheDir -Recurse -Filter "ffmpeg.exe" `
      -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cached) { $candidates += $cached.FullName }
  }
  foreach ($candidate in $candidates) {
    if ($candidate -and (Test-Path -LiteralPath $candidate)) {
      $probe = $FfprobeExe
      if ([string]::IsNullOrWhiteSpace($probe)) {
        $sibling = Join-Path (Split-Path -Parent $candidate) "ffprobe.exe"
        if (Test-Path -LiteralPath $sibling) { $probe = $sibling }
      }
      Write-EvidenceEvent "ffmpeg-resolved" "ffmpeg=$candidate ffprobe=$probe"
      return [ordered]@{ ffmpeg = $candidate; ffprobe = $probe }
    }
  }

  New-Item -ItemType Directory -Path $cacheDir -Force | Out-Null
  $headers = @{ "User-Agent" = "suborno-human-evidence" }
  # Direct release-asset URLs, no api.github.com call: unauthenticated
  # API requests from shared runner IPs are rate-limited (403), which
  # made Start fail before any recorder state existed on both jobs.
  $assetName = "ffmpeg-master-latest-win64-gpl.zip"
  $releaseBase = "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest"
  $zip = Join-Path $cacheDir $assetName
  Invoke-WebRequest -Headers $headers -Uri "$releaseBase/$assetName" -OutFile $zip
  $sumsFile = Join-Path $cacheDir "checksums.sha256"
  Invoke-WebRequest -Headers $headers -Uri "$releaseBase/checksums.sha256" `
    -OutFile $sumsFile
  $expected = (Get-Content $sumsFile |
    Where-Object { $_ -match [regex]::Escape($assetName) } |
    Select-Object -First 1) -split '\s+' | Select-Object -First 1
  $actual = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLowerInvariant()
  if ($actual -ne $expected.ToLowerInvariant()) {
    throw "FFmpeg SHA-256 mismatch for $assetName."
  }
  Expand-Archive -Path $zip -DestinationPath $cacheDir -Force
  Remove-Item -LiteralPath $zip -Force
  $ffmpeg = Get-ChildItem -LiteralPath $cacheDir -Recurse -Filter "ffmpeg.exe" |
    Select-Object -First 1
  if (-not $ffmpeg) { throw "ffmpeg.exe not found after extract." }
  $ffprobe = Get-ChildItem -LiteralPath $cacheDir -Recurse -Filter "ffprobe.exe" |
    Select-Object -First 1
  $probePath = if ($ffprobe) { $ffprobe.FullName } else { "" }
  Write-EvidenceEvent "ffmpeg-downloaded" `
    "ffmpeg=$($ffmpeg.FullName) sha256=$actual"
  return [ordered]@{ ffmpeg = $ffmpeg.FullName; ffprobe = $probePath }
}

function Start-EvidenceRecorder {
  if ($FrameRate -lt 1.0 -or $FrameRate -gt 10.0) {
    throw "Human evidence frame rate must be between 1 and 10 fps."
  }
  if ($script:EvidenceDirectory -notmatch 'suborno-human-evidence') {
    throw "Refusing to reset an evidence directory without the suborno-human-evidence marker: $script:EvidenceDirectory"
  }
  if (Test-Path -LiteralPath $script:EvidenceDirectory) {
    Remove-Item -LiteralPath $script:EvidenceDirectory -Recurse -Force
  }
  New-Item -ItemType Directory -Path $script:ScreenshotsDirectory -Force | Out-Null
  Write-EvidenceEvent "recording-start-requested" `
    "frameRate=$FrameRate directory=$script:EvidenceDirectory format=MP4"
  $tools = Resolve-Ffmpeg
  Save-CheckpointScreenshot "00-before-install"

  $scriptPath = [IO.Path]::GetFullPath($PSCommandPath)
  $arguments = @(
    "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ('"' + $scriptPath + '"'),
    "-Action", "Record", "-EvidenceDirectory", ('"' + $script:EvidenceDirectory + '"'),
    "-Label", ('"' + $Label + '"'), "-FrameRate",
    $FrameRate.ToString([Globalization.CultureInfo]::InvariantCulture),
    "-FfmpegExe", ('"' + $tools.ffmpeg + '"'),
    "-FfprobeExe", ('"' + $tools.ffprobe + '"')
  ) -join " "
  $process = Start-Process -FilePath "powershell.exe" -ArgumentList $arguments `
    -WindowStyle Hidden -PassThru -RedirectStandardOutput $script:RecorderStdoutPath `
    -RedirectStandardError $script:RecorderStderrPath

  $deadline = [DateTime]::UtcNow.AddSeconds(60)
  while ([DateTime]::UtcNow -lt $deadline) {
    if ((Test-Path -LiteralPath $script:ReadyPath) -and
        (Test-Path -LiteralPath $script:StatePath)) {
      $state = Get-Content -LiteralPath $script:StatePath -Raw | ConvertFrom-Json
      if ([int]$state.processId -ne $process.Id) {
        throw "Human evidence recorder state PID $($state.processId) does not match started PID $($process.Id)."
      }
      Write-EvidenceEvent "recording-started" "pid=$($process.Id) ffmpegPid=$($state.ffmpegPid)"
      return
    }
    $process.Refresh()
    if ($process.HasExited) {
      Show-EvidenceDiagnostics "recorder exited before recording started"
      throw "Human evidence recorder exited before recording started; see diagnostics above."
    }
    Start-Sleep -Milliseconds 200
  }
  Show-EvidenceDiagnostics "recorder did not become ready within 60 seconds"
  throw "Human evidence recorder did not start FFmpeg within 60 seconds; see diagnostics above."
}

function Invoke-EvidenceRecorder {
  if ([string]::IsNullOrWhiteSpace($FfmpegExe) -or
      -not (Test-Path -LiteralPath $FfmpegExe)) {
    throw "Human evidence Record requires a valid -FfmpegExe path."
  }
  $startedUtc = [DateTime]::UtcNow
  $screen = [System.Windows.Forms.SystemInformation]::VirtualScreen
  $width = [Math]::Min(960, $screen.Width)
  if (($width % 2) -ne 0) { $width-- }
  $height = [int][Math]::Round($screen.Height * $width / $screen.Width)
  if (($height % 2) -ne 0) { $height++ }

  # Record to MKV first: if the job is killed, MKV stays playable, and
  # Stop remuxes to MP4 (H.264, faststart) that plays everywhere. The
  # old Motion-JPEG AVI did not play in common players.
  $ffmpegArgs = @(
    "-hide_banner", "-y",
    "-f", "gdigrab", "-framerate",
    $FrameRate.ToString([Globalization.CultureInfo]::InvariantCulture),
    "-draw_mouse", "1", "-i", "desktop",
    "-vf", "scale=${width}:${height}",
    "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p",
    "-r", $FrameRate.ToString([Globalization.CultureInfo]::InvariantCulture),
    ('"' + $script:RawVideoPath + '"')
  ) -join " "
  $startInfo = New-Object System.Diagnostics.ProcessStartInfo
  $startInfo.FileName = $FfmpegExe
  $startInfo.Arguments = $ffmpegArgs
  $startInfo.UseShellExecute = $false
  $startInfo.RedirectStandardInput = $true
  $startInfo.RedirectStandardOutput = $true
  $startInfo.RedirectStandardError = $true
  $startInfo.CreateNoWindow = $true
  $ffmpeg = New-Object System.Diagnostics.Process
  $ffmpeg.StartInfo = $startInfo
  $logWriter = [IO.StreamWriter]::new($script:FfmpegLogPath, $false,
    [Text.UTF8Encoding]::new($false))
  $logWriter.AutoFlush = $true
  $onLine = {
    if ($null -ne $EventArgs.Data) { $logWriter.WriteLine($EventArgs.Data) }
  }
  Register-ObjectEvent -InputObject $ffmpeg -EventName ErrorDataReceived `
    -Action $onLine | Out-Null
  Register-ObjectEvent -InputObject $ffmpeg -EventName OutputDataReceived `
    -Action $onLine | Out-Null
  if (-not $ffmpeg.Start()) { throw "FFmpeg failed to start." }
  $ffmpeg.BeginErrorReadLine()
  $ffmpeg.BeginOutputReadLine()

  try {
    # State first, ready second: if FFmpeg dies during startup the
    # state file still exists, so Stop can diagnose the real failure
    # instead of reporting a misleading "state is missing".
    $state = [ordered]@{
      processId = $PID
      ffmpegPid = $ffmpeg.Id
      ffmpegExe = $FfmpegExe
      ffprobeExe = $FfprobeExe
      label = $Label
      frameRate = $FrameRate
      startedUtc = $startedUtc.ToString("o")
      width = $width
      height = $height
      captureMode = "gdigrab"
    }
    [IO.File]::WriteAllText($script:StatePath,
      ($state | ConvertTo-Json), [Text.UTF8Encoding]::new($false))
    # Ready only once FFmpeg is alive and the MKV is actually growing.
    # If gdigrab cannot capture on this runner (device missing, no
    # interactive desktop, encoder error) FFmpeg exits early or never
    # writes data, and Stop then reported only "raw MKV is missing",
    # masking the real capture failure and producing no video at all.
    # Fall back to feeding screenshot frames to FFmpeg over a pipe:
    # CopyFromScreen is the same path the checkpoint screenshots use,
    # so if screenshots work, the video works.
    $captureMode = "gdigrab"
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    $ready = $false
    while ([DateTime]::UtcNow -lt $deadline) {
      if ($ffmpeg.HasExited) { break }
      if ((Test-Path -LiteralPath $script:RawVideoPath) -and
          (Get-Item -LiteralPath $script:RawVideoPath).Length -gt 4096) {
        $ready = $true
        break
      }
      Start-Sleep -Milliseconds 250
    }
    if (-not $ready) {
      $exitInfo = "still running without video data"
      if ($ffmpeg.HasExited) { $exitInfo = "exit code $($ffmpeg.ExitCode)" }
      Write-EvidenceEvent "gdigrab-failed-fallback" `
        "gdigrab produced no MKV within 10 seconds ($exitInfo); switching to screenshot frame pipe"
      if (-not $ffmpeg.HasExited) {
        try { $ffmpeg.Kill() } catch { }
        $ffmpeg.WaitForExit(10000) | Out-Null
      }
      $ffmpeg.Dispose()
      Remove-Item -LiteralPath $script:RawVideoPath -Force `
        -ErrorAction SilentlyContinue
      $captureMode = "frame-pipe"
      $pipeArgs = @(
        "-hide_banner", "-y",
        "-f", "image2pipe", "-framerate",
        $FrameRate.ToString([Globalization.CultureInfo]::InvariantCulture),
        "-i", "-",
        "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p",
        "-r", $FrameRate.ToString([Globalization.CultureInfo]::InvariantCulture),
        ('"' + $script:RawVideoPath + '"')
      ) -join " "
      $pipeInfo = New-Object System.Diagnostics.ProcessStartInfo
      $pipeInfo.FileName = $FfmpegExe
      $pipeInfo.Arguments = $pipeArgs
      $pipeInfo.UseShellExecute = $false
      $pipeInfo.RedirectStandardInput = $true
      $pipeInfo.RedirectStandardOutput = $true
      $pipeInfo.RedirectStandardError = $true
      $pipeInfo.CreateNoWindow = $true
      $ffmpeg = New-Object System.Diagnostics.Process
      $ffmpeg.StartInfo = $pipeInfo
      Register-ObjectEvent -InputObject $ffmpeg -EventName ErrorDataReceived `
        -Action $onLine | Out-Null
      Register-ObjectEvent -InputObject $ffmpeg -EventName OutputDataReceived `
        -Action $onLine | Out-Null
      if (-not $ffmpeg.Start()) { throw "FFmpeg frame-pipe fallback failed to start." }
      $ffmpeg.BeginErrorReadLine()
      $ffmpeg.BeginOutputReadLine()
      $state["captureMode"] = $captureMode
      [IO.File]::WriteAllText($script:StatePath,
        ($state | ConvertTo-Json), [Text.UTF8Encoding]::new($false))
    }
    [IO.File]::WriteAllText($script:ReadyPath, "ready`n",
      [Text.UTF8Encoding]::new($false))

    if ($captureMode -eq "frame-pipe") {
      $frameIntervalMs = [int](1000.0 / $FrameRate)
      $stdin = $ffmpeg.StandardInput.BaseStream
      # do/while: at least one frame even if Stop arrives immediately,
      # otherwise FFmpeg gets an empty pipe and writes no MKV at all.
      do {
        if (([DateTime]::UtcNow - $startedUtc).TotalMinutes -gt 45) {
          throw "Human evidence recorder exceeded the 45-minute safety limit."
        }
        if ($ffmpeg.HasExited) {
          throw "FFmpeg frame-pipe died before typing finished with code $($ffmpeg.ExitCode); see ffmpeg-record.log."
        }
        $frameStart = [DateTime]::UtcNow
        $shot = New-DesktopBitmap
        try {
          $frame = New-Object System.Drawing.Bitmap($width, $height)
          try {
            $graphics = [System.Drawing.Graphics]::FromImage($frame)
            try {
              $graphics.DrawImage($shot, 0, 0, $width, $height)
            } finally {
              $graphics.Dispose()
            }
            $memory = New-Object IO.MemoryStream
            try {
              $frame.Save($memory, [System.Drawing.Imaging.ImageFormat]::Jpeg)
              $bytes = $memory.ToArray()
              $stdin.Write($bytes, 0, $bytes.Length)
              $stdin.Flush()
            } finally {
              $memory.Dispose()
            }
          } finally {
            $frame.Dispose()
          }
        } finally {
          $shot.Dispose()
        }
        $elapsedMs = ([DateTime]::UtcNow - $frameStart).TotalMilliseconds
        $sleepMs = [int]($frameIntervalMs - $elapsedMs)
        if ($sleepMs -gt 0) { Start-Sleep -Milliseconds $sleepMs }
      } while (-not (Test-Path -LiteralPath $script:StopPath))
      # Closing stdin ends the image2pipe input; FFmpeg finalizes MKV.
      $ffmpeg.StandardInput.Close()
    } else {
      while (-not (Test-Path -LiteralPath $script:StopPath)) {
        if (([DateTime]::UtcNow - $startedUtc).TotalMinutes -gt 45) {
          throw "Human evidence recorder exceeded the 45-minute safety limit."
        }
        if ($ffmpeg.HasExited) {
          throw "FFmpeg died before typing finished with code $($ffmpeg.ExitCode); see ffmpeg-record.log."
        }
        Start-Sleep -Milliseconds 500
      }
      # 'q' asks FFmpeg to finalize the file cleanly.
      $ffmpeg.StandardInput.WriteLine("q")
      $ffmpeg.StandardInput.Flush()
    }
    if (-not $ffmpeg.WaitForExit(30000)) {
      $ffmpeg.Kill()
      throw "FFmpeg did not stop within 30 seconds."
    }
    if ($ffmpeg.ExitCode -ne 0) {
      throw "FFmpeg exited with code $($ffmpeg.ExitCode); see ffmpeg-record.log."
    }
  } finally {
    # HasExited throws if the process never started; never let the
    # cleanup mask the real recorder failure.
    try {
      if (-not $ffmpeg.HasExited) { $ffmpeg.Kill() }
    } catch { }
    $logWriter.Dispose()
    $ffmpeg.Dispose()
  }
  Write-Host "[HUMAN-EVIDENCE] recorder stopped"
}

function Stop-EvidenceRecorder {
  if ((Test-Path -LiteralPath $script:VideoPath) -and
      (Test-Path -LiteralPath $script:ManifestPath) -and
      -not (Test-Path -LiteralPath $script:StatePath)) {
    Write-Host "[HUMAN-EVIDENCE] already finalized: $script:VideoPath"
    return
  }
  if (-not (Test-Path -LiteralPath $script:StatePath)) {
    # Start never got far enough to write state (for example the
    # FFmpeg download failed). Surface the real Start error from the
    # logs instead of masking it behind "state is missing".
    Show-EvidenceDiagnostics "recorder state missing at Stop; Start failed earlier"
    throw "Human evidence recording never started; see diagnostics above for the Start failure."
  }
  $state = Get-Content -LiteralPath $script:StatePath -Raw | ConvertFrom-Json
  $script:FrameRate = [double]$state.frameRate
  Save-CheckpointScreenshot "99-final-state"
  [IO.File]::WriteAllText($script:StopPath, "stop`n", [Text.UTF8Encoding]::new($false))
  $recorderDied = $false
  $recorder = Get-Process -Id ([int]$state.processId) -ErrorAction SilentlyContinue
  if (-not $recorder) {
    # Still finalize whatever video exists so the user can watch it,
    # but remember the failure and throw after the manifest is
    # written: a dead recorder is never reported as complete proof.
    $recorderDied = $true
    Show-EvidenceDiagnostics "recorder died before typing finished"
  } elseif (-not $recorder.WaitForExit(60000)) {
    Stop-Process -Id $recorder.Id -Force -ErrorAction SilentlyContinue
    throw "Human evidence recorder did not stop within 60 seconds; raw video was preserved for diagnosis."
  }
  if (-not (Test-Path -LiteralPath $script:RawVideoPath) -or
      (Get-Item -LiteralPath $script:RawVideoPath).Length -lt 4096) {
    # Never mask the capture failure behind the missing file: dump
    # the ffmpeg/recorder log tails into the job log first.
    Show-EvidenceDiagnostics "raw MKV missing or too small at Stop"
    throw "Human evidence raw MKV is missing or too small: $script:RawVideoPath (see diagnostics above)"
  }

  $ffmpegExe = [string]$state.ffmpegExe
  if (-not (Test-Path -LiteralPath $ffmpegExe)) {
    $ffmpegExe = (Resolve-Ffmpeg).ffmpeg
  }
  # Remux MKV -> MP4 without re-encoding; fall back to re-encode only
  # if stream copy fails. faststart puts the moov atom first so the
  # MP4 plays immediately in browsers and common players.
  $convertLog = Join-Path $script:EvidenceDirectory "ffmpeg-convert.log"
  # Invoke-NativeTool, not "& $ffmpegExe ... 2> log": PowerShell 5.1
  # raises FFmpeg's normal stderr banner as a terminating
  # RemoteException under $ErrorActionPreference = "Stop".
  $remux = Invoke-NativeTool -FilePath $ffmpegExe -StderrPath $convertLog `
    -Arguments @("-hide_banner", "-y", "-i", $script:RawVideoPath, "-c", "copy",
      "-movflags", "+faststart", $script:VideoPath)
  if ($remux.exitCode -ne 0 -or -not (Test-Path -LiteralPath $script:VideoPath)) {
    $encodeFallback = Invoke-NativeTool -FilePath $ffmpegExe -StderrPath $convertLog `
      -AppendStderr `
      -Arguments @("-hide_banner", "-y", "-i", $script:RawVideoPath, "-c:v", "libx264",
        "-preset", "veryfast", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        $script:VideoPath)
    if ($encodeFallback.exitCode -ne 0) {
      throw "FFmpeg MKV to MP4 conversion failed; see ffmpeg-convert.log."
    }
  }

  $videoStream = [IO.File]::OpenRead($script:VideoPath)
  try {
    $videoLength = $videoStream.Length
    $videoHeader = New-Object byte[] 12
    if ($videoStream.Read($videoHeader, 0, 12) -ne 12) {
      throw "Human evidence video failed MP4 validation: $script:VideoPath"
    }
  } finally {
    $videoStream.Dispose()
  }
  $ftyp = [Text.Encoding]::ASCII.GetString($videoHeader, 4, 4)
  if ($videoLength -lt 4096 -or $ftyp -ne "ftyp") {
    throw "Human evidence video failed MP4 validation: $script:VideoPath"
  }

  $durationSeconds = $null
  $ffprobeExe = [string]$state.ffprobeExe
  if (-not [string]::IsNullOrWhiteSpace($ffprobeExe) -and
      (Test-Path -LiteralPath $ffprobeExe)) {
    $probe = Invoke-NativeTool -FilePath $ffprobeExe `
      -Arguments @("-v", "error", "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1", $script:VideoPath)
    $probeOut = $probe.stdout.Trim()
    if ($probe.exitCode -eq 0 -and $probeOut) {
      $durationSeconds = [Math]::Round([double]$probeOut, 3)
    }
  }
  if ($null -eq $durationSeconds -or $durationSeconds -le 0) {
    $started = [DateTime]::Parse([string]$state.startedUtc,
      [Globalization.CultureInfo]::InvariantCulture,
      [Globalization.DateTimeStyles]::RoundtripKind)
    $durationSeconds = [Math]::Round(
      ([DateTime]::UtcNow - $started.ToUniversalTime()).TotalSeconds, 3)
  }

  $screenshots = @(Get-ChildItem -LiteralPath $script:ScreenshotsDirectory -Filter "*.png" |
    Sort-Object Name | ForEach-Object {
      [ordered]@{
        name = $_.Name
        bytes = $_.Length
        sha256 = Get-Sha256Hex $_.FullName
      }
    })
  if ($screenshots.Count -lt 4) {
    throw "Human evidence requires before-install and after-typing full/taskbar screenshots; found $($screenshots.Count)."
  }
  $events = @()
  if (Test-Path -LiteralPath $script:EventsPath) {
    $events = @(Get-Content -LiteralPath $script:EventsPath |
      Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
      ForEach-Object { $_ | ConvertFrom-Json })
  }
  $manifest = [ordered]@{
    schemaVersion = 2
    label = $state.label
    githubSha = $env:GITHUB_SHA
    githubRunId = $env:GITHUB_RUN_ID
    githubJob = $env:GITHUB_JOB
    recordingStartedUtc = $state.startedUtc
    recordingStoppedUtc = [DateTime]::UtcNow.ToString("o")
    frameRate = $FrameRate
    captureMode = [string]$state.captureMode
    durationSeconds = $durationSeconds
    width = [int]$state.width
    height = [int]$state.height
    video = [ordered]@{
      name = [IO.Path]::GetFileName($script:VideoPath)
      format = "MP4 (H.264, FFmpeg gdigrab)"
      bytes = $videoLength
      sha256 = Get-Sha256Hex $script:VideoPath
    }
    screenshots = $screenshots
    events = $events
    note = "Video and screenshots are visual evidence only; exact typed-text and registry assertions in the typing report remain the pass/fail proof."
  }
  [IO.File]::WriteAllText($script:ManifestPath,
    ($manifest | ConvertTo-Json -Depth 8), [Text.UTF8Encoding]::new($false))
  Write-EvidenceEvent "recording-finalized" `
    "video=$script:VideoPath durationSeconds=$durationSeconds bytes=$videoLength sha256=$($manifest.video.sha256)"

  Remove-Item -LiteralPath $script:RawVideoPath -Force -ErrorAction SilentlyContinue
  $localCache = Join-Path $script:EvidenceDirectory "ffmpeg-cache"
  if (Test-Path -LiteralPath $localCache) {
    Remove-Item -LiteralPath $localCache -Recurse -Force -ErrorAction SilentlyContinue
  }
  Remove-Item -LiteralPath @($script:ReadyPath, $script:StopPath, $script:StatePath) `
    -Force -ErrorAction SilentlyContinue
  if ($recorderDied) {
    throw "Human evidence recorder died before typing finished; video was finalized for diagnosis but is not complete evidence."
  }
}

switch ($Action) {
  "Start" { Start-EvidenceRecorder }
  "Record" { Invoke-EvidenceRecorder }
  "Checkpoint" { Save-CheckpointScreenshot $Label }
  "Stop" { Stop-EvidenceRecorder }
}
