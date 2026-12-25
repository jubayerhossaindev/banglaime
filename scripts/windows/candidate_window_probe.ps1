# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
<#
.SYNOPSIS
  Candidate popup E2E probe: real typing in Notepad must show the
  vertical candidate list (number badges, one UIA-selected item)
  under the caret in each of the three themes (Light/Dark/Green,
  screenshot per theme, theme proven by sampled background pixels),
  without stealing focus. The ~140 ms slide+fade is sampled and
  logged; missing a mid-animation frame is reported, not hidden,
  and is not by itself a failure (the deterministic easing contract
  is pinned by the portable CandidateAnimation unit test). With
  Windows client-area animation off (reduced motion) every sampled
  frame must already be at full opacity.
#>
[CmdletBinding()]
param(
  [string]$ArtifactDirectory = $env:RUNNER_TEMP
)
$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class CandidateProbeNative {
  public delegate bool EnumProc(IntPtr hwnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr hwnd, StringBuilder text, int max);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int max);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetLayeredWindowAttributes(IntPtr hwnd, out uint key, out byte alpha, out uint flags);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
  [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hwnd);
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool fAttach);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  public static bool ForceForeground(IntPtr hwnd) {
    uint fgPid; uint fgTid = GetWindowThreadProcessId(GetForegroundWindow(), out fgPid);
    uint selfTid = GetCurrentThreadId();
    bool attached = fgTid != 0 && fgTid != selfTid && AttachThreadInput(selfTid, fgTid, true);
    bool ok = SetForegroundWindow(hwnd);
    BringWindowToTop(hwnd);
    if (attached) AttachThreadInput(selfTid, fgTid, false);
    return ok;
  }
  [DllImport("user32.dll")] public static extern bool SystemParametersInfo(uint action, uint param, IntPtr value, uint flags);
  [DllImport("oleacc.dll")] public static extern int AccessibleObjectFromWindow(IntPtr hwnd, uint objectId, ref Guid iid, [MarshalAs(UnmanagedType.Interface)] out object accessible);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
'@

# SPI_GETCLIENTAREAANIMATION / SPI_SETCLIENTAREAANIMATION.
$script:SpiGetClientAreaAnimation = 0x1042
$script:SpiSetClientAreaAnimation = 0x1043

function Find-CandidateWindow {
  $script:found = [IntPtr]::Zero
  $callback = [CandidateProbeNative+EnumProc]{
    param($hwnd, $lParam)
    if ([CandidateProbeNative]::IsWindowVisible($hwnd)) {
      $class = [Text.StringBuilder]::new(256)
      [void][CandidateProbeNative]::GetClassName($hwnd, $class, $class.Capacity)
      if ($class.ToString().StartsWith('SubornoIMECandidateWindow')) {
        $script:found = $hwnd
        return $false
      }
    }
    return $true
  }
  [void][CandidateProbeNative]::EnumWindows($callback, [IntPtr]::Zero)
  return $script:found
}

$script:SettingsPath = 'HKCU:\Software\Suborno'
function Set-SubornoSettings([hashtable]$Values) {
  if (-not (Test-Path -LiteralPath $script:SettingsPath)) {
    New-Item -Path $script:SettingsPath | Out-Null
  }
  foreach ($name in $Values.Keys) {
    New-ItemProperty -LiteralPath $script:SettingsPath -Name $name `
      -PropertyType DWord -Value $Values[$name] -Force | Out-Null
  }
  # Bump SettingsRevision to the next stable (even) value so the
  # per-keystroke fast path in ReloadSettings cannot serve the
  # stale snapshot (same contract SettingsStore::Save publishes).
  $revision = 0
  $existing = Get-ItemProperty -LiteralPath $script:SettingsPath `
    -Name 'SettingsRevision' -ErrorAction SilentlyContinue
  if ($null -ne $existing) { $revision = [int]$existing.SettingsRevision }
  $next = $revision - ($revision % 2) + 2
  New-ItemProperty -LiteralPath $script:SettingsPath -Name 'SettingsRevision' `
    -PropertyType DWord -Value $next -Force | Out-Null
}

function Get-CandidateAlpha([IntPtr]$Hwnd) {
  $key = [uint32]0; $alpha = [byte]0; $flags = [uint32]0
  if ([CandidateProbeNative]::GetLayeredWindowAttributes($Hwnd, [ref]$key, [ref]$alpha, [ref]$flags)) {
    return [int]$alpha
  }
  return -1
}

# Type a word and return the candidate HWND plus alpha/top samples
# taken from the first sighting through the settle window.
function Show-Candidate([int]$SampleMs) {
  [System.Windows.Forms.SendKeys]::SendWait('^a{DEL}')
  Start-Sleep -Milliseconds 150
  $candidate = [IntPtr]::Zero
  foreach ($ch in 'amar'.ToCharArray()) {
    [System.Windows.Forms.SendKeys]::SendWait([string]$ch)
    $deadline = [DateTime]::UtcNow.AddMilliseconds(800)
    while ([DateTime]::UtcNow -lt $deadline) {
      $candidate = Find-CandidateWindow
      if ($candidate -ne [IntPtr]::Zero) { break }
      Start-Sleep -Milliseconds 10
    }
    if ($candidate -ne [IntPtr]::Zero) { break }
  }
  if ($candidate -eq [IntPtr]::Zero) {
    throw 'Candidate window never appeared while typing (Bangla mode/layout precondition or candidate regression).'
  }
  $samples = [Collections.Generic.List[object]]::new()
  $watch = [Diagnostics.Stopwatch]::StartNew()
  while ($watch.ElapsedMilliseconds -lt $SampleMs) {
    $rect = [CandidateProbeNative+RECT]::new()
    [void][CandidateProbeNative]::GetWindowRect($candidate, [ref]$rect)
    $samples.Add([pscustomobject]@{
        Ms = $watch.ElapsedMilliseconds; Top = $rect.Top
        Alpha = Get-CandidateAlpha $candidate
      })
    Start-Sleep -Milliseconds 5
  }
  return @{ Hwnd = $candidate; Samples = $samples }
}

function Assert-FocusInNotepad($Notepad, [string]$Where) {
  $fgPid = [uint32]0
  [void][CandidateProbeNative]::GetWindowThreadProcessId(
    [CandidateProbeNative]::GetForegroundWindow(), [ref]$fgPid)
  if ($fgPid -ne $Notepad.Id) {
    $fgHwnd = [CandidateProbeNative]::GetForegroundWindow()
    $fgClass = [Text.StringBuilder]::new(256)
    [void][CandidateProbeNative]::GetClassName($fgHwnd, $fgClass, $fgClass.Capacity)
    $fgTitle = [Text.StringBuilder]::new(512)
    [void][CandidateProbeNative]::GetWindowText($fgHwnd, $fgTitle, $fgTitle.Capacity)
    $fgName = try { (Get-Process -Id $fgPid -ErrorAction Stop).ProcessName } catch { 'unknown' }
    throw "[$Where] Foreground pid $fgPid ($fgName class=$($fgClass.ToString()) title='$($fgTitle.ToString())') is not Notepad ($($Notepad.Id)); candidate stole focus."
  }
}

function Assert-CandidateShape([IntPtr]$Candidate, [string]$Where) {
  $title = [Text.StringBuilder]::new(512)
  [void][CandidateProbeNative]::GetWindowText($Candidate, $title, $title.Capacity)
  Write-Host "[$Where] title: $($title.ToString())"
  if ($title.ToString() -notmatch '1\.') {
    throw "[$Where] Candidate title has no numbered entries: $($title.ToString())"
  }
  $rect = [CandidateProbeNative+RECT]::new()
  [void][CandidateProbeNative]::GetWindowRect($Candidate, [ref]$rect)
  $width = $rect.Right - $rect.Left; $height = $rect.Bottom - $rect.Top
  Write-Host "[$Where] rect $($rect.Left),$($rect.Top) ${width}x${height}"
  if ($width -lt 100 -or $height -lt 60) {
    throw "[$Where] Candidate popup implausibly small: ${width}x${height}"
  }
  if ((Get-CandidateAlpha $Candidate) -notin @(-1, 255)) {
    throw "[$Where] Candidate alpha stuck below 255 after animation settle."
  }

  $root = [System.Windows.Automation.AutomationElement]::FromHandle($Candidate)
  if ($null -eq $root) { throw "[$Where] UIA root for candidate window is null." }
  $items = $root.FindAll([System.Windows.Automation.TreeScope]::Descendants,
    [System.Windows.Automation.PropertyCondition]::new(
      [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
      [System.Windows.Automation.ControlType]::ListItem))
  Write-Host "[$Where] UIA list items: $($items.Count)"
  $all = $root.FindAll([System.Windows.Automation.TreeScope]::Descendants,
    [System.Windows.Automation.Condition]::TrueCondition)
  Write-Host "[$Where] UIA descendants: $($all.Count) root='$($root.Current.Name)' type=$($root.Current.ControlType.ProgrammaticName)"
  for ($i = 0; $i -lt [Math]::Min($all.Count, 20); $i++) {
    Write-Host "[$Where] UIA node $($i + 1): '$($all[$i].Current.Name)' $($all[$i].Current.ControlType.ProgrammaticName)"
  }
  $iid = [Guid]'618736E0-3C3D-11CF-810C-00AA00389B71'
  $msaa = $null
  $hr = [CandidateProbeNative]::AccessibleObjectFromWindow($Candidate, [uint32]4294967292, [ref]$iid, [ref]$msaa)
  if ($hr -eq 0 -and $null -ne $msaa) {
    Write-Host "[$Where] MSAA childCount=$($msaa.accChildCount) name='$($msaa.accName(0))' role=$($msaa.accRole(0))"
    for ($i = 1; $i -le $msaa.accChildCount; $i++) {
      Write-Host "[$Where] MSAA child ${i}: '$($msaa.accName($i))' role=$($msaa.accRole($i)) state=$($msaa.accState($i))"
    }
  } else {
    Write-Host "[$Where] MSAA AccessibleObjectFromWindow hr=$hr"
  }
  if ($items.Count -lt 2) { throw "[$Where] UIA exposes $($items.Count) candidate items, need >= 2 for vertical check." }
  $selected = 0
  $previousTop = $null; $firstLeft = $null
  for ($i = 0; $i -lt $items.Count; $i++) {
    $item = $items[$i]
    $name = $item.Current.Name
    $bounds = $item.Current.BoundingRectangle
    Write-Host "[$Where] item $($i + 1): '$name' at $($bounds.Left),$($bounds.Top)"
    # Number badge contract: entries are labelled "1. ...", "2. ...".
    if ($name -notmatch ('^' + ($i + 1) + '\.')) {
      throw "[$Where] Candidate item $($i + 1) lacks its number badge label: '$name'"
    }
    # Vertical list: same left edge, strictly increasing tops.
    if ($null -eq $firstLeft) { $firstLeft = $bounds.Left }
    if ([Math]::Abs($bounds.Left - $firstLeft) -gt 2) {
      throw "[$Where] Candidate items are not left-aligned (not vertical): left $($bounds.Left) vs $firstLeft"
    }
    if ($null -ne $previousTop -and $bounds.Top -le $previousTop) {
      throw "[$Where] Candidate items do not stack downward (not vertical): top $($bounds.Top) after $previousTop"
    }
    $previousTop = $bounds.Top
    $pattern = $null
    if ($item.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$pattern)) {
      if ($pattern.Current.IsSelected) { $selected++ }
    }
  }
  if ($selected -ne 1) {
    throw "[$Where] UIA selected candidate count is $selected, expected exactly 1."
  }
  return $rect
}

function Save-Screenshot([object]$Rect, [string]$Name, [int[]]$ExpectedBg) {
  if (-not $ArtifactDirectory -or -not (Test-Path $ArtifactDirectory)) {
    Write-Host "[SCREENSHOT] skipped (no artifact directory): $Name"
    return
  }
  $width = [Math]::Max(1, $Rect.Right - $Rect.Left)
  $height = [Math]::Max(1, $Rect.Bottom - $Rect.Top)
  $bitmap = [Drawing.Bitmap]::new($width, $height)
  $graphics = [Drawing.Graphics]::FromImage($bitmap)
  try {
    $graphics.CopyFromScreen($Rect.Left, $Rect.Top, 0, 0, $bitmap.Size)
    $shot = Join-Path $ArtifactDirectory $Name
    $bitmap.Save($shot, [Drawing.Imaging.ImageFormat]::Png)
    Write-Host "[SCREENSHOT] $shot"
    # Theme proof: some sampled pixel must be near the theme's
    # windowBg token (Theme.h), so a screenshot of the wrong theme
    # (e.g. Green silently falling back to Dark) fails here.
    $matched = $false
    for ($y = 2; $y -lt $height -and -not $matched; $y += 3) {
      for ($x = 2; $x -lt $width; $x += 3) {
        $pixel = $bitmap.GetPixel($x, $y)
        $distance = [Math]::Abs($pixel.R - $ExpectedBg[0]) +
                    [Math]::Abs($pixel.G - $ExpectedBg[1]) +
                    [Math]::Abs($pixel.B - $ExpectedBg[2])
        if ($distance -le 24) { $matched = $true; break }
      }
    }
    if (-not $matched) {
      throw "Screenshot $Name has no pixel near expected theme background RGB($($ExpectedBg -join ',')); theme did not apply."
    }
  } finally {
    $graphics.Dispose(); $bitmap.Dispose()
  }
}

# Deterministic precondition (same registry contract the desktop
# typing E2E uses): Avro layout (CurrentLayout=3), Bangla mode on,
# vertical candidate window and sliding effect enabled.
Set-SubornoSettings @{
  CurrentLayout = 3; ImeEnabled = 1; ShowCandidateWindow = 1
  EnableSlidingEffect = 1; Orientation = 0
}

# ThemeId values (Types.h): Light=6, Default/Dark=0, Green=10.
# Expected cardBg tokens from Theme.h: the candidate popup paints
# cardBg, not windowBg (CI 51812440572 screenshot: dark card
# RGB(24,33,28), distance 28 from windowBg RGB(16,22,19)).
$themes = @(
  @{ Name = 'light'; Id = 6;  Bg = @(233, 246, 236) },
  @{ Name = 'dark';  Id = 0;  Bg = @(24, 33, 28) },
  @{ Name = 'green'; Id = 10; Bg = @(11, 90, 58) }
)

$notepad = Start-Process -FilePath (Join-Path $env:SystemRoot 'System32\notepad.exe') -PassThru
$clientAreaAnimationWasOn = $null
try {
  $deadline = [DateTime]::UtcNow.AddSeconds(15)
  do {
    $notepad.Refresh()
    if ($notepad.MainWindowHandle -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 200
  } while ([DateTime]::UtcNow -lt $deadline)
  if ($notepad.MainWindowHandle -eq [IntPtr]::Zero) { throw 'Notepad window did not appear.' }
  [void][CandidateProbeNative]::SetForegroundWindow($notepad.MainWindowHandle)
  Start-Sleep -Milliseconds 500

  foreach ($theme in $themes) {
    Set-SubornoSettings @{ Theme = $theme.Id }
    # Deterministic precondition: Notepad must own the foreground
    # before typing (a settings broadcast can raise the host Top Bar).
    # The post-show Assert-FocusInNotepad still proves the candidate
    # itself did not steal focus.
    $fgDeadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
      # A leftover WordPad from the previous CI step held the
      # foreground and plain SetForegroundWindow was refused
      # (foreground lock); attach to its input queue first.
      [void][CandidateProbeNative]::ForceForeground($notepad.MainWindowHandle)
      $fgPid = [uint32]0
      [void][CandidateProbeNative]::GetWindowThreadProcessId(
        [CandidateProbeNative]::GetForegroundWindow(), [ref]$fgPid)
      if ($fgPid -eq $notepad.Id) { break }
      Start-Sleep -Milliseconds 100
    } while ([DateTime]::UtcNow -lt $fgDeadline)
    if ($fgPid -ne $notepad.Id) {
      throw "[$($theme.Name)] Notepad never became foreground before typing (fg pid $fgPid); refusing to type into another app."
    }
    $shown = Show-Candidate -SampleMs 600
    $fade = @($shown.Samples | Where-Object { $_.Alpha -ge 0 -and $_.Alpha -lt 255 })
    $tops = @($shown.Samples | ForEach-Object { $_.Top } | Select-Object -Unique)
    Write-Host ("[ANIMATION:{0}] samples={1} fadeFrames={2} distinctTops={3} firstAlpha={4} lastAlpha={5}" -f `
        $theme.Name, $shown.Samples.Count, $fade.Count, $tops.Count,
        $shown.Samples[0].Alpha, $shown.Samples[$shown.Samples.Count - 1].Alpha)
    $rect = Assert-CandidateShape $shown.Hwnd $theme.Name
    Assert-FocusInNotepad $notepad $theme.Name
    Save-Screenshot $rect "candidate-$($theme.Name).png" $theme.Bg
    # Dismiss the composition before the next theme so the next
    # show is a fresh hidden->shown edge.
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep -Milliseconds 200
  }

  # Reduced motion: client-area animation off must give an instant,
  # full-opacity show (no fade frames at all).
  $enabled = [Runtime.InteropServices.Marshal]::AllocHGlobal(4)
  try {
    [void][CandidateProbeNative]::SystemParametersInfo(
      $script:SpiGetClientAreaAnimation, 0, $enabled, 0)
    $clientAreaAnimationWasOn = [Runtime.InteropServices.Marshal]::ReadInt32($enabled) -ne 0
  } finally { [Runtime.InteropServices.Marshal]::FreeHGlobal($enabled) }
  [void][CandidateProbeNative]::SystemParametersInfo(
    $script:SpiSetClientAreaAnimation, 0, [IntPtr]::Zero, 0)
  try {
    $shown = Show-Candidate -SampleMs 400
    $fade = @($shown.Samples | Where-Object { $_.Alpha -ge 0 -and $_.Alpha -lt 255 })
    Write-Host ("[REDUCED-MOTION] samples={0} fadeFrames={1}" -f $shown.Samples.Count, $fade.Count)
    if ($fade.Count -gt 0) {
      throw "Reduced motion still animated: $($fade.Count) fade frame(s) sampled."
    }
    [void](Assert-CandidateShape $shown.Hwnd 'reduced-motion')
    Assert-FocusInNotepad $notepad 'reduced-motion'
  } finally {
    if ($clientAreaAnimationWasOn) {
      [void][CandidateProbeNative]::SystemParametersInfo(
        $script:SpiSetClientAreaAnimation, 0, [IntPtr]1, 0)
    }
  }
  Write-Host 'PASS: vertical candidate with badges in Light/Dark/Green, focus in Notepad, reduced motion instant.'
} finally {
  try { Stop-Process -Id $notepad.Id -Force -ErrorAction SilentlyContinue } catch { Write-Verbose $_.Exception.Message }
}
