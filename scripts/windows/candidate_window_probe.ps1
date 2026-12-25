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
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetLayeredWindowAttributes(IntPtr hwnd, out uint key, out byte alpha, out uint flags);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, IntPtr extra);
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr hwnd);
  public static void ClickWindowCenter(IntPtr hwnd) {
    RECT r; GetWindowRect(hwnd, out r);
    int x = (r.Left + r.Right) / 2, y = (r.Top + r.Bottom) / 2;
    SetCursorPos(x, y);
    mouse_event(0x0002, 0, 0, 0, IntPtr.Zero); // LEFTDOWN
    mouse_event(0x0004, 0, 0, 0, IntPtr.Zero); // LEFTUP
  }
  public static void FocusWindow(IntPtr hwnd) {
    uint pid; uint target = GetWindowThreadProcessId(hwnd, out pid);
    uint current = GetCurrentThreadId();
    bool attached = target != 0 && target != current && AttachThreadInput(current, target, true);
    try { SetForegroundWindow(hwnd); SetFocus(hwnd); }
    finally { if (attached) AttachThreadInput(current, target, false); }
  }
  [DllImport("user32.dll")] public static extern bool SystemParametersInfo(uint action, uint param, IntPtr value, uint flags);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint RegisterWindowMessage(string name);
  [DllImport("user32.dll")] public static extern bool SendNotifyMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)]
  public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr child, string cls, string title);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public static void NotifySettingsChanged() {
    uint m = RegisterWindowMessage("SubornoIME_SettingsChanged");
    if (m == 0) return;
    SendNotifyMessage(new IntPtr(0xffff), m, IntPtr.Zero, IntPtr.Zero);
    // HWND_BROADCAST never reaches message-only watcher windows;
    // post directly to each SubornoSettingsWatcherWindow exactly
    // like SettingsStore::NotifySettingsChanged does in product.
    IntPtr watcher = IntPtr.Zero;
    for (int posted = 0; posted < 256; ++posted) {
      watcher = FindWindowEx(new IntPtr(-3), watcher, "SubornoSettingsWatcherWindow", null);
      if (watcher == IntPtr.Zero) break;
      PostMessage(watcher, m, IntPtr.Zero, IntPtr.Zero);
    }
  }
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
  # Same broadcast the host sends on Save; without it the TSF
  # instance in Notepad only learns via the async RegNotify thread
  # and the first candidate frame can paint the previous theme
  # (CI run 51806528127: Dark screenshot still Light).
  [CandidateProbeNative]::NotifySettingsChanged()
  Start-Sleep -Milliseconds 350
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
    throw "[$Where] Foreground pid $fgPid is not Notepad ($($Notepad.Id)); candidate stole focus."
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
    # cardBg token (Theme.h), so a screenshot of the wrong theme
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
# Expected cardBg tokens from Theme.h (CandidateWindow paints
# palette.cardBg, not windowBg; distance Light 27 / Dark 28 /
# Green 47 from windowBg, so windowBg expectations fail Dark/Green).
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
  # Foreground must provably be Notepad before typing: the WordPad
  # leg before this probe can leave its window foreground (CI run
  # 51800264521: fg pid was WordPad, probe typed there and the
  # focus assert failed). Condition-wait with retry, then assert.
  $fgDeadline = [DateTime]::UtcNow.AddSeconds(10)
  do {
    [CandidateProbeNative]::FocusWindow($notepad.MainWindowHandle)
    [CandidateProbeNative]::ClickWindowCenter($notepad.MainWindowHandle)
    Start-Sleep -Milliseconds 250
    $fgPid = [uint32]0
    [void][CandidateProbeNative]::GetWindowThreadProcessId(
      [CandidateProbeNative]::GetForegroundWindow(), [ref]$fgPid)
  } while ($fgPid -ne $notepad.Id -and [DateTime]::UtcNow -lt $fgDeadline)
  if ($fgPid -ne $notepad.Id) {
    throw "Notepad never became foreground (fg pid $fgPid); candidate probe cannot type."
  }

  foreach ($theme in $themes) {
    Set-SubornoSettings @{ Theme = $theme.Id }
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
