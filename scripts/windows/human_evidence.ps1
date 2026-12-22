#requires -Version 5.1
param(
  [Parameter(Mandatory = $true)]
  [ValidateSet("Start", "Record", "Checkpoint", "Stop")]
  [string]$Action,
  [Parameter(Mandatory = $true)][string]$EvidenceDirectory,
  [Parameter(Mandatory = $false)][string]$Label = "human-typing",
  [Parameter(Mandatory = $false)][double]$FrameRate = 1.0
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$script:EvidenceDirectory = [IO.Path]::GetFullPath($EvidenceDirectory)
$script:FramesDirectory = Join-Path $script:EvidenceDirectory "frames"
$script:ScreenshotsDirectory = Join-Path $script:EvidenceDirectory "screenshots"
$script:EventsPath = Join-Path $script:EvidenceDirectory "events.jsonl"
$script:StatePath = Join-Path $script:EvidenceDirectory "recorder-state.json"
$script:ReadyPath = Join-Path $script:EvidenceDirectory "recorder.ready"
$script:StopPath = Join-Path $script:EvidenceDirectory "recorder.stop"
$script:FrameIndexPath = Join-Path $script:EvidenceDirectory "frames.csv"
$script:RecorderStdoutPath = Join-Path $script:EvidenceDirectory "recorder.stdout.log"
$script:RecorderStderrPath = Join-Path $script:EvidenceDirectory "recorder.stderr.log"
$script:VideoPath = Join-Path $script:EvidenceDirectory "human-install-to-typing.avi"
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

function Save-VideoFrame([string]$Path, [DateTime]$StartedUtc) {
  $source = New-DesktopBitmap
  try {
    # 960px wide is plenty to read the typed text in evidence video and
    # roughly halves resize/JPEG CPU versus 1280px on the shared runner.
    $targetWidth = [Math]::Min(960, $source.Width)
    if (($targetWidth % 2) -ne 0) { $targetWidth-- }
    $targetHeight = [int][Math]::Round($source.Height * $targetWidth / $source.Width)
    if (($targetHeight % 2) -ne 0) { $targetHeight++ }
    $frame = New-Object System.Drawing.Bitmap($targetWidth, $targetHeight,
      [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    try {
      $graphics = [System.Drawing.Graphics]::FromImage($frame)
      try {
        $graphics.InterpolationMode =
          [System.Drawing.Drawing2D.InterpolationMode]::Bilinear
        $graphics.DrawImage($source, 0, 0, $targetWidth, $targetHeight)
        $elapsed = [DateTime]::UtcNow - $StartedUtc
        $overlayText = "{0} UTC  +{1:hh\:mm\:ss}  {2}" -f `
          [DateTime]::UtcNow.ToString("yyyy-MM-dd HH:mm:ss"), $elapsed, $Label
        $barHeight = 30
        $brush = New-Object System.Drawing.SolidBrush(
          [System.Drawing.Color]::FromArgb(220, 0, 0, 0))
        $font = New-Object System.Drawing.Font("Arial", 14,
          [System.Drawing.FontStyle]::Bold)
        try {
          $graphics.FillRectangle($brush, 0, $targetHeight - $barHeight,
            $targetWidth, $barHeight)
          $graphics.DrawString($overlayText, $font,
            [System.Drawing.Brushes]::White, 8, $targetHeight - $barHeight + 4)
        } finally {
          $font.Dispose()
          $brush.Dispose()
        }
      } finally {
        $graphics.Dispose()
      }

      # Encoder enumeration is not free; resolve it once per recorder
      # process instead of on every captured frame.
      if (-not $script:JpegCodec) {
        $script:JpegCodec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() |
          Where-Object { $_.MimeType -eq "image/jpeg" } |
          Select-Object -First 1
      }
      $codec = $script:JpegCodec
      if (-not $codec) { throw "Human evidence: JPEG encoder is unavailable." }
      $parameters = New-Object System.Drawing.Imaging.EncoderParameters(1)
      try {
        $parameters.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter(
          [System.Drawing.Imaging.Encoder]::Quality, [long]55)
        $frame.Save($Path, $codec, $parameters)
      } finally {
        $parameters.Dispose()
      }
      return [ordered]@{ width = $targetWidth; height = $targetHeight }
    } finally {
      $frame.Dispose()
    }
  } finally {
    $source.Dispose()
  }
}

function Start-EvidenceRecorder {
  if ($FrameRate -lt 0.2 -or $FrameRate -gt 5.0) {
    throw "Human evidence frame rate must be between 0.2 and 5 fps."
  }
  if ($script:EvidenceDirectory -notmatch 'suborno-human-evidence') {
    throw "Refusing to reset an evidence directory without the suborno-human-evidence marker: $script:EvidenceDirectory"
  }
  if (Test-Path -LiteralPath $script:EvidenceDirectory) {
    Remove-Item -LiteralPath $script:EvidenceDirectory -Recurse -Force
  }
  New-Item -ItemType Directory -Path $script:FramesDirectory -Force | Out-Null
  New-Item -ItemType Directory -Path $script:ScreenshotsDirectory -Force | Out-Null
  Write-EvidenceEvent "recording-start-requested" "frameRate=$FrameRate directory=$script:EvidenceDirectory"
  Save-CheckpointScreenshot "00-before-install"

  $scriptPath = [IO.Path]::GetFullPath($PSCommandPath)
  $arguments = @(
    "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ('"' + $scriptPath + '"'),
    "-Action", "Record", "-EvidenceDirectory", ('"' + $script:EvidenceDirectory + '"'),
    "-Label", ('"' + $Label + '"'), "-FrameRate",
    $FrameRate.ToString([Globalization.CultureInfo]::InvariantCulture)
  ) -join " "
  $process = Start-Process -FilePath "powershell.exe" -ArgumentList $arguments `
    -WindowStyle Hidden -PassThru -RedirectStandardOutput $script:RecorderStdoutPath `
    -RedirectStandardError $script:RecorderStderrPath

  $deadline = [DateTime]::UtcNow.AddSeconds(20)
  while ([DateTime]::UtcNow -lt $deadline) {
    if ((Test-Path -LiteralPath $script:ReadyPath) -and
        (Test-Path -LiteralPath $script:StatePath)) {
      $state = Get-Content -LiteralPath $script:StatePath -Raw | ConvertFrom-Json
      if ([int]$state.processId -ne $process.Id) {
        throw "Human evidence recorder state PID $($state.processId) does not match started PID $($process.Id)."
      }
      Write-EvidenceEvent "recording-started" "pid=$($process.Id) firstFrameReady=true"
      return
    }
    $process.Refresh()
    if ($process.HasExited) {
      $stderr = if (Test-Path -LiteralPath $script:RecorderStderrPath) {
        Get-Content -LiteralPath $script:RecorderStderrPath -Raw
      } else { "" }
      throw "Human evidence recorder exited before its first frame. $stderr"
    }
    Start-Sleep -Milliseconds 200
  }
  throw "Human evidence recorder did not produce its first frame within 20 seconds."
}

function Invoke-EvidenceRecorder {
  New-Item -ItemType Directory -Path $script:FramesDirectory -Force | Out-Null
  $startedUtc = [DateTime]::UtcNow
  $frameNumber = 0
  $consecutiveFailures = 0
  $intervalMilliseconds = [int][Math]::Round(1000.0 / $FrameRate)
  $nextFrameUtc = $startedUtc
  [IO.File]::WriteAllText($script:FrameIndexPath,
    "frame,timestampUtc,elapsedSeconds,bytes`n", [Text.UTF8Encoding]::new($false))

  while (-not (Test-Path -LiteralPath $script:StopPath)) {
    if (([DateTime]::UtcNow - $startedUtc).TotalMinutes -gt 45) {
      throw "Human evidence recorder exceeded the 45-minute safety limit."
    }
    try {
      $frameNumber++
      $framePath = Join-Path $script:FramesDirectory ("frame-{0:D6}.jpg" -f $frameNumber)
      $dimensions = Save-VideoFrame $framePath $startedUtc
      # Length check only here; Stop-EvidenceRecorder validates every
      # frame's JPEG markers before muxing. Reading each frame back in
      # full on every capture wasted runner CPU during typing.
      $frameLength = (Get-Item -LiteralPath $framePath).Length
      if ($frameLength -lt 1024) {
        throw "Captured frame is not a valid JPEG: $framePath"
      }
      $now = [DateTime]::UtcNow
      $indexLine = "{0},{1},{2},{3}`n" -f $frameNumber, $now.ToString("o"),
        ([Math]::Round(($now - $startedUtc).TotalSeconds, 3)), $frameLength
      [IO.File]::AppendAllText($script:FrameIndexPath, $indexLine,
        [Text.UTF8Encoding]::new($false))
      if ($frameNumber -eq 1) {
        $state = [ordered]@{
          processId = $PID
          label = $Label
          frameRate = $FrameRate
          startedUtc = $startedUtc.ToString("o")
          width = $dimensions.width
          height = $dimensions.height
        }
        [IO.File]::WriteAllText($script:StatePath,
          ($state | ConvertTo-Json), [Text.UTF8Encoding]::new($false))
        [IO.File]::WriteAllText($script:ReadyPath, "ready`n",
          [Text.UTF8Encoding]::new($false))
      }
      $consecutiveFailures = 0
    } catch {
      $consecutiveFailures++
      Write-Warning "Human evidence frame capture failed ($consecutiveFailures): $($_.Exception.Message)"
      if ($frameNumber -le 1 -or $consecutiveFailures -gt 10) { throw }
    }
    # If a capture overran its slot (slow runner), drop the missed slots
    # instead of bursting back-to-back captures that starve the typing
    # test of CPU; the frame index timestamps keep the real timing.
    $nextFrameUtc = $nextFrameUtc.AddMilliseconds($intervalMilliseconds)
    if ($nextFrameUtc -lt [DateTime]::UtcNow) {
      $nextFrameUtc = [DateTime]::UtcNow.AddMilliseconds($intervalMilliseconds)
    }
    $sleepMilliseconds = [int][Math]::Max(50,
      ($nextFrameUtc - [DateTime]::UtcNow).TotalMilliseconds)
    Start-Sleep -Milliseconds $sleepMilliseconds
  }
  Write-Host "[HUMAN-EVIDENCE] recorder stopped after $frameNumber frames"
}

function Write-FourCc($Writer, [string]$Value) {
  $bytes = [Text.Encoding]::ASCII.GetBytes($Value)
  if ($bytes.Length -ne 4) { throw "FourCC must be exactly four bytes: $Value" }
  $Writer.Write($bytes)
}

function Write-UInt32($Writer, [long]$Value) {
  $Writer.Write([uint32]$Value)
}

function Write-Int32($Writer, [long]$Value) {
  $Writer.Write([int32]$Value)
}

function New-MotionJpegAvi($Frames, [int]$Width, [int]$Height) {
  $frameBytes = @($Frames | ForEach-Object { [IO.File]::ReadAllBytes($_.FullName) })
  $maxFrameBytes = ($frameBytes | ForEach-Object { $_.Length } |
    Measure-Object -Maximum).Maximum
  $moviSize = 4
  foreach ($bytes in $frameBytes) {
    $moviSize += 8 + $bytes.Length + ($bytes.Length % 2)
  }
  $indexSize = 16 * $frameBytes.Count
  $riffSize = 4 + (8 + 192) + (8 + $moviSize) + (8 + $indexSize)
  $microsecondsPerFrame = [int][Math]::Round(1000000.0 / $FrameRate)

  $stream = [IO.File]::Open($script:VideoPath, [IO.FileMode]::Create,
    [IO.FileAccess]::Write, [IO.FileShare]::None)
  $writer = New-Object IO.BinaryWriter($stream)
  try {
    Write-FourCc $writer "RIFF"; Write-UInt32 $writer $riffSize
    Write-FourCc $writer "AVI "

    Write-FourCc $writer "LIST"; Write-UInt32 $writer 192
    Write-FourCc $writer "hdrl"
    Write-FourCc $writer "avih"; Write-UInt32 $writer 56
    Write-UInt32 $writer $microsecondsPerFrame
    Write-UInt32 $writer ([Math]::Ceiling($maxFrameBytes * $FrameRate))
    Write-UInt32 $writer 0
    Write-UInt32 $writer 0x10
    Write-UInt32 $writer $frameBytes.Count
    Write-UInt32 $writer 0
    Write-UInt32 $writer 1
    Write-UInt32 $writer $maxFrameBytes
    Write-UInt32 $writer $Width
    Write-UInt32 $writer $Height
    1..4 | ForEach-Object { Write-UInt32 $writer 0 }

    Write-FourCc $writer "LIST"; Write-UInt32 $writer 116
    Write-FourCc $writer "strl"
    Write-FourCc $writer "strh"; Write-UInt32 $writer 56
    Write-FourCc $writer "vids"; Write-FourCc $writer "MJPG"
    Write-UInt32 $writer 0
    $writer.Write([uint16]0); $writer.Write([uint16]0)
    Write-UInt32 $writer 0
    # Stop rejects fractional rates before muxing, so scale/rate is exact fps.
    Write-UInt32 $writer 1
    Write-UInt32 $writer ([int][Math]::Round($FrameRate))
    Write-UInt32 $writer 0
    Write-UInt32 $writer $frameBytes.Count
    Write-UInt32 $writer $maxFrameBytes
    Write-Int32 $writer -1
    Write-UInt32 $writer 0
    $writer.Write([int16]0); $writer.Write([int16]0)
    $writer.Write([int16]$Width); $writer.Write([int16]$Height)

    Write-FourCc $writer "strf"; Write-UInt32 $writer 40
    Write-UInt32 $writer 40
    Write-Int32 $writer $Width
    Write-Int32 $writer $Height
    $writer.Write([uint16]1); $writer.Write([uint16]24)
    Write-FourCc $writer "MJPG"
    Write-UInt32 $writer ($Width * $Height * 3)
    Write-Int32 $writer 0; Write-Int32 $writer 0
    Write-UInt32 $writer 0; Write-UInt32 $writer 0

    Write-FourCc $writer "LIST"; Write-UInt32 $writer $moviSize
    Write-FourCc $writer "movi"
    $offsets = New-Object System.Collections.Generic.List[long]
    $offset = 4
    foreach ($bytes in $frameBytes) {
      $offsets.Add($offset)
      Write-FourCc $writer "00dc"; Write-UInt32 $writer $bytes.Length
      $writer.Write($bytes)
      if (($bytes.Length % 2) -ne 0) { $writer.Write([byte]0) }
      $offset += 8 + $bytes.Length + ($bytes.Length % 2)
    }

    Write-FourCc $writer "idx1"; Write-UInt32 $writer $indexSize
    for ($i = 0; $i -lt $frameBytes.Count; $i++) {
      Write-FourCc $writer "00dc"
      Write-UInt32 $writer 0x10
      Write-UInt32 $writer $offsets[$i]
      Write-UInt32 $writer $frameBytes[$i].Length
    }
    $writer.Flush()
  } finally {
    $writer.Dispose()
    $stream.Dispose()
  }
}

function Stop-EvidenceRecorder {
  if ((Test-Path -LiteralPath $script:VideoPath) -and
      (Test-Path -LiteralPath $script:ManifestPath) -and
      -not (Test-Path -LiteralPath $script:StatePath)) {
    Write-Host "[HUMAN-EVIDENCE] already finalized: $script:VideoPath"
    return
  }
  if (-not (Test-Path -LiteralPath $script:StatePath)) {
    throw "Human evidence recorder state is missing; recording did not start: $script:StatePath"
  }
  $state = Get-Content -LiteralPath $script:StatePath -Raw | ConvertFrom-Json
  $script:FrameRate = [double]$state.frameRate
  if ([Math]::Abs($FrameRate - [Math]::Round($FrameRate)) -gt 0.0001) {
    throw "Human evidence AVI muxing requires an integral frame rate; got $FrameRate."
  }
  Save-CheckpointScreenshot "99-final-state"
  [IO.File]::WriteAllText($script:StopPath, "stop`n", [Text.UTF8Encoding]::new($false))
  $recorder = Get-Process -Id ([int]$state.processId) -ErrorAction SilentlyContinue
  if (-not $recorder) {
    throw "Human evidence recorder died before typing finished; frames were preserved and the video was not finalized as complete evidence."
  }
  if (-not $recorder.WaitForExit(30000)) {
    Stop-Process -Id $recorder.Id -Force -ErrorAction SilentlyContinue
    throw "Human evidence recorder did not stop within 30 seconds; frames were preserved for diagnosis."
  }

  $frames = @(Get-ChildItem -LiteralPath $script:FramesDirectory -Filter "frame-*.jpg" |
    Sort-Object Name)
  if ($frames.Count -lt 2) {
    throw "Human evidence video requires at least two frames; found $($frames.Count)."
  }
  $frameIndexLines = @(Get-Content -LiteralPath $script:FrameIndexPath |
    Where-Object { $_ -and $_ -notlike "frame,*" })
  if ($frameIndexLines.Count -ne $frames.Count) {
    throw "Human evidence frame index count $($frameIndexLines.Count) does not match frame files $($frames.Count)."
  }
  $lastFrameTimestamp = [DateTime]::Parse(
    ($frameIndexLines[-1] -split ",")[1], [Globalization.CultureInfo]::InvariantCulture,
    [Globalization.DateTimeStyles]::RoundtripKind)
  if (([DateTime]::UtcNow - $lastFrameTimestamp.ToUniversalTime()).TotalSeconds -gt 15) {
    throw "Human evidence recorder stopped producing frames before typing finished; last frame was $lastFrameTimestamp."
  }
  foreach ($frame in $frames) {
    # Seek to the JPEG SOI/EOI markers instead of reading every frame in
    # full; the marker assertion is unchanged, the I/O is not.
    $stream = [IO.File]::OpenRead($frame.FullName)
    try {
      $markers = New-Object byte[] 4
      if ($stream.Length -lt 1024 -or $stream.Read($markers, 0, 2) -ne 2 -or
          $markers[0] -ne 0xFF -or $markers[1] -ne 0xD8) {
        throw "Human evidence frame is not a valid JPEG: $($frame.FullName)"
      }
      [void]$stream.Seek(-2, [IO.SeekOrigin]::End)
      if ($stream.Read($markers, 2, 2) -ne 2 -or
          $markers[2] -ne 0xFF -or $markers[3] -ne 0xD9) {
        throw "Human evidence frame is not a valid JPEG: $($frame.FullName)"
      }
    } finally {
      $stream.Dispose()
    }
  }

  New-MotionJpegAvi $frames ([int]$state.width) ([int]$state.height)
  $videoStream = [IO.File]::OpenRead($script:VideoPath)
  try {
    $videoLength = $videoStream.Length
    $videoHeader = New-Object byte[] 12
    if ($videoStream.Read($videoHeader, 0, 12) -ne 12) {
      throw "Human evidence video failed RIFF/AVI validation: $script:VideoPath"
    }
  } finally {
    $videoStream.Dispose()
  }
  $riff = [Text.Encoding]::ASCII.GetString($videoHeader, 0, 4)
  $avi = [Text.Encoding]::ASCII.GetString($videoHeader, 8, 4)
  if ($videoLength -lt 4096 -or $riff -ne "RIFF" -or $avi -ne "AVI ") {
    throw "Human evidence video failed RIFF/AVI validation: $script:VideoPath"
  }
  $declaredRiffSize = [BitConverter]::ToUInt32($videoHeader, 4)
  if (($declaredRiffSize + 8) -ne $videoLength) {
    throw "Human evidence video size does not match its RIFF header."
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
    schemaVersion = 1
    label = $state.label
    githubSha = $env:GITHUB_SHA
    githubRunId = $env:GITHUB_RUN_ID
    githubJob = $env:GITHUB_JOB
    recordingStartedUtc = $state.startedUtc
    recordingStoppedUtc = [DateTime]::UtcNow.ToString("o")
    frameRate = $FrameRate
    frameCount = $frames.Count
    durationSeconds = [Math]::Round($frames.Count / $FrameRate, 3)
    width = [int]$state.width
    height = [int]$state.height
    video = [ordered]@{
      name = [IO.Path]::GetFileName($script:VideoPath)
      format = "Motion JPEG AVI"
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
    "video=$script:VideoPath frames=$($frames.Count) bytes=$videoLength sha256=$($manifest.video.sha256)"

  Remove-Item -LiteralPath $script:FramesDirectory -Recurse -Force
  Remove-Item -LiteralPath @($script:ReadyPath, $script:StopPath, $script:StatePath) `
    -Force -ErrorAction SilentlyContinue
}

switch ($Action) {
  "Start" { Start-EvidenceRecorder }
  "Record" { Invoke-EvidenceRecorder }
  "Checkpoint" { Save-CheckpointScreenshot $Label }
  "Stop" { Stop-EvidenceRecorder }
}
