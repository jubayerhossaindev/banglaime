[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$SubornoExePath,
  [Parameter(Mandatory=$true)][string]$ProfileActivatorPath,
  [Parameter(Mandatory=$true)][string]$TypingScriptPath,
  [Parameter(Mandatory=$true)][string]$ArtifactDirectory,
  [string]$RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path,
  [string]$CommitSha = $env:GITHUB_SHA,
  [switch]$RunTyping,
  [switch]$IsolatedRunnerConfirmed,
  [ValidateRange(1,30)][int]$TypingTimeoutMinutes = 13
)
$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0
if (-not $IsolatedRunnerConfirmed) { throw "A disposable Windows runner must be explicitly confirmed before UI/TSF E2E mutates per-user state." }
$SubornoExePath = (Resolve-Path -LiteralPath $SubornoExePath).Path
$ProfileActivatorPath = (Resolve-Path -LiteralPath $ProfileActivatorPath).Path
$TypingScriptPath = (Resolve-Path -LiteralPath $TypingScriptPath).Path
$RepositoryRoot = (Resolve-Path -LiteralPath $RepositoryRoot).Path
$ArtifactDirectory = [IO.Path]::GetFullPath($ArtifactDirectory)
$dirs = @($ArtifactDirectory,(Join-Path $ArtifactDirectory "screenshots"),(Join-Path $ArtifactDirectory "uia"),(Join-Path $ArtifactDirectory "logs"),(Join-Path $ArtifactDirectory "traces"))
foreach ($dir in $dirs) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }

$script:Results = [System.Collections.Generic.List[object]]::new()
$script:Events = [System.Collections.Generic.List[object]]::new()
$script:Gaps = [System.Collections.Generic.List[object]]::new()
$script:DesktopReady = $false
$script:UIAReady = $false

function Add-Event([string]$Action,[string]$Detail) {
  $script:Events.Add([pscustomobject]@{timestamp_utc=[DateTime]::UtcNow.ToString("o");action=$Action;detail=$Detail}) | Out-Null
}
function Add-Result {
  param([string]$Id,[string]$Name,[ValidateSet("PASS","FAIL","BLOCKED","SKIPPED","NOT RUN","IN PROGRESS")][string]$Status,[string]$Details,[long]$DurationMs=0,[string[]]$Evidence=@())
  $script:Results.Add([pscustomobject]@{id=$Id;name=$Name;status=$Status;details=$Details;duration_ms=$DurationMs;evidence=@($Evidence)}) | Out-Null
  Add-Event "test-result" ($Id + " " + $Status + ": " + $Details)
}

$native = @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public sealed class SubornoWindow {
 public long Hwnd {get;set;} public int Pid {get;set;} public string Title {get;set;} public string ClassName {get;set;}
 public bool Visible {get;set;} public int Left {get;set;} public int Top {get;set;} public int Right {get;set;} public int Bottom {get;set;}
}
public static class SubornoNative {
 [StructLayout(LayoutKind.Sequential)] private struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
 private delegate bool EnumProc(IntPtr hwnd,IntPtr data);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc cb,IntPtr data);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetWindowText(IntPtr hwnd,StringBuilder text,int count);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr hwnd,StringBuilder text,int count);
 [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hwnd);
 [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr hwnd,out RECT rect);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32.dll",SetLastError=true)] private static extern IntPtr OpenInputDesktop(uint flags,bool inherit,uint access);
 [DllImport("user32.dll",SetLastError=true)] private static extern bool CloseDesktop(IntPtr desktop);
 public static bool HasInputDesktop() { IntPtr h=OpenInputDesktop(0,false,1); if(h==IntPtr.Zero)return false; CloseDesktop(h); return true; }
 public static SubornoWindow[] WindowsForPid(int pid) {
  List<SubornoWindow> items=new List<SubornoWindow>();
  EnumWindows(delegate(IntPtr h,IntPtr unused) {
   uint owner=0; GetWindowThreadProcessId(h,out owner); if((int)owner!=pid)return true;
   RECT r; if(!GetWindowRect(h,out r))r=new RECT();
   StringBuilder t=new StringBuilder(512),c=new StringBuilder(256); GetWindowText(h,t,t.Capacity); GetClassName(h,c,c.Capacity);
   items.Add(new SubornoWindow{Hwnd=h.ToInt64(),Pid=(int)owner,Title=t.ToString(),ClassName=c.ToString(),Visible=IsWindowVisible(h),Left=r.Left,Top=r.Top,Right=r.Right,Bottom=r.Bottom});
   return true;
  },IntPtr.Zero);
  return items.ToArray();
 }
}
'@
Add-Type -TypeDefinition $native -Language CSharp
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
try { Add-Type -AssemblyName UIAutomationClient; Add-Type -AssemblyName UIAutomationTypes; $script:UIAReady=$true } catch { $script:UIAReady=$false }
$script:DesktopReady = [SubornoNative]::HasInputDesktop()
$os = Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue
$exe = Get-Item -LiteralPath $SubornoExePath
$osName = if($os){$os.Caption}else{"Unavailable"}
$osBuild = if($os){$os.BuildNumber}else{"Unavailable"}
@(
 "Repository: $RepositoryRoot"
 "Commit: $CommitSha"
 "UTC: $([DateTime]::UtcNow.ToString('o'))"
 "OS: $osName / build $osBuild"
 "PowerShell: $($PSVersionTable.PSVersion)"
 "Process bits: $([IntPtr]::Size * 8)"
 "User interactive: $([Environment]::UserInteractive)"
 "Input desktop: $script:DesktopReady"
 "UI Automation assemblies: $script:UIAReady"
 "Suborno: $SubornoExePath"
 "Suborno file version: $($exe.VersionInfo.FileVersion)"
 "Profile activator: $ProfileActivatorPath"
 "Desktop typing script: $TypingScriptPath"
 "GitHub run: $env:GITHUB_RUN_ID attempt $env:GITHUB_RUN_ATTEMPT"
) | Set-Content -LiteralPath (Join-Path $ArtifactDirectory "environment.txt") -Encoding UTF8

function Get-AppWindows([int]$Pid) { return @([SubornoNative]::WindowsForPid($Pid)) }
function Wait-AppWindow([int]$Pid,[string]$Title) {
 $limit=[DateTime]::UtcNow.AddSeconds(30)
 do {
  $found=@(Get-AppWindows $Pid | Where-Object {$_.Visible -and $_.Title -like "*$Title*"} | Select-Object -First 1)
  if($found.Count){return $found[0]}
  Start-Sleep -Milliseconds 250
 } while([DateTime]::UtcNow -lt $limit)
 $seen=@(Get-AppWindows $Pid | ForEach-Object {"$($_.Title) [$($_.ClassName)] visible=$($_.Visible)"}) -join "; "
 throw "Did not find window '$Title' for PID $Pid. Found: $seen"
}
function Save-Screenshot([string]$Path) {
 $bounds=[System.Windows.Forms.SystemInformation]::VirtualScreen
 if($bounds.Width -le 0 -or $bounds.Height -le 0){throw "Invalid virtual screen bounds."}
 $bmp=New-Object System.Drawing.Bitmap($bounds.Width,$bounds.Height)
 $g=[System.Drawing.Graphics]::FromImage($bmp)
 try {$g.CopyFromScreen($bounds.Left,$bounds.Top,0,0,$bmp.Size,[System.Drawing.CopyPixelOperation]::SourceCopy);$bmp.Save($Path,[System.Drawing.Imaging.ImageFormat]::Png)}
 finally {$g.Dispose();$bmp.Dispose()}
}
function Save-UIATree($Window,[string]$Path) {
 if(-not $script:UIAReady){throw "UI Automation assemblies unavailable."}
 $root=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]::new([long]$Window.Hwnd))
 if($null -eq $root){throw "UIA did not expose HWND $($Window.Hwnd)."}
 $walker=[System.Windows.Automation.TreeWalker]::ControlViewWalker
 $queue=[System.Collections.Generic.Queue[object]]::new();$queue.Enqueue([pscustomobject]@{e=$root;d=0})
 $nodes=[System.Collections.Generic.List[object]]::new();$truncated=$false
 while($queue.Count -gt 0) {
  if($nodes.Count -ge 250){$truncated=$true;break}
  $entry=$queue.Dequeue();$cur=$entry.e.Current;$rect=$cur.BoundingRectangle
  $nodes.Add([pscustomobject]@{depth=$entry.d;name=[string]$cur.Name;automation_id=[string]$cur.AutomationId;control_type=[string]$cur.ControlType.ProgrammaticName;class_name=[string]$cur.ClassName;enabled=[bool]$cur.IsEnabled;offscreen=[bool]$cur.IsOffscreen;keyboard_focusable=[bool]$cur.IsKeyboardFocusable;bounds=@{x=$rect.X;y=$rect.Y;width=$rect.Width;height=$rect.Height}}) | Out-Null
  if($entry.d -ge 8){continue}
  try {$child=$walker.GetFirstChild($entry.e);while($null -ne $child){$queue.Enqueue([pscustomobject]@{e=$child;d=$entry.d+1});$child=$walker.GetNextSibling($child)}} catch {$script:Gaps.Add([pscustomobject]@{window=$Window.Title;issue=$_.Exception.Message})|Out-Null}
 }
 $unnamed=@($nodes|Where-Object{[string]::IsNullOrWhiteSpace($_.name) -and $_.control_type -notmatch "Pane|Window|TitleBar|Custom"}).Count
 if($nodes.Count -le 1){$script:Gaps.Add([pscustomobject]@{window=$Window.Title;issue="No descendant controls exposed in UIA control view."})|Out-Null}
 if($unnamed -gt 0){$script:Gaps.Add([pscustomobject]@{window=$Window.Title;issue="$unnamed UIA elements have no accessible name."})|Out-Null}
 $data=[pscustomobject]@{window=$Window;node_count=$nodes.Count;unnamed_element_count=$unnamed;truncated=$truncated;nodes=@($nodes)}
 $data|ConvertTo-Json -Depth 10|Set-Content -LiteralPath $Path -Encoding UTF8
 return $data
}
function Invoke-AppWindowScenario([string]$Id,[string]$Title,[string]$Arg,[string]$Shot) {
 $timer=[Diagnostics.Stopwatch]::StartNew();$owned=$null
 try {
  $existing=@(Get-Process -Name Suborno -ErrorAction SilentlyContinue)
  if($existing.Count){throw "Pre-existing Suborno process detected (PID $(@($existing|ForEach-Object{$_.Id}) -join ', ')); refusing to interact."}
  Add-Event "application-start" "Start Suborno $Arg"
  $owned=Start-Process -FilePath $SubornoExePath -ArgumentList $Arg -WorkingDirectory (Split-Path -Parent $SubornoExePath) -PassThru
  $win=Wait-AppWindow $owned.Id $Title
  $visible=@(Get-AppWindows $owned.Id|Where-Object{$_.Visible})
  if(-not $visible.Count){throw "No visible Suborno window to capture."}
  $uiaFiles=[System.Collections.Generic.List[string]]::new()
  foreach($w in $visible) {
   if($script:UIAReady) {
    $safe=($w.Title -replace '[^A-Za-z0-9_-]','-');if(-not $safe){$safe=$w.ClassName}
    $p=Join-Path (Join-Path $ArtifactDirectory "uia") ($Id+"-"+$safe+"-"+$w.Hwnd+".json")
    try {$snap=Save-UIATree $w $p;$uiaFiles.Add($p)|Out-Null} catch {$script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$_.Exception.Message})|Out-Null}
   }
  }
  $shotPath=Join-Path (Join-Path $ArtifactDirectory "screenshots") $Shot
  Save-Screenshot $shotPath
  if($script:UIAReady -and $uiaFiles.Count){Add-Result ($Id+"-UIA") "$Title UI Automation tree" "PASS" "Captured UIA data for $($uiaFiles.Count) visible window(s); gaps recorded separately." 0 @($uiaFiles)}
  elseif(-not $script:UIAReady){Add-Result ($Id+"-UIA") "$Title UI Automation tree" "BLOCKED" "UI Automation assemblies could not be loaded."}
  else {Add-Result ($Id+"-UIA") "$Title UI Automation tree" "BLOCKED" "No UIA tree snapshot could be collected."}
  Add-Result ($Id+"-VISUAL") "$Title screenshot" "PASS" "Captured actual Windows desktop while window was visible." 0 @($shotPath)
  $quit=Start-Process -FilePath $SubornoExePath -ArgumentList "--quit" -PassThru -Wait
  if($quit.ExitCode -ne 0){throw "Suborno --quit returned $($quit.ExitCode)."}
  if(-not $owned.WaitForExit(8000)){throw "Test-owned Suborno PID $($owned.Id) did not exit after --quit."}
  Add-Event "application-shutdown" "Owned Suborno PID $($owned.Id) exited."
  Add-Result $Id "$Title launch, visible-window assertion, capture and shutdown" "PASS" "Found $Title; saved screenshot/UIA evidence; owned process exited cleanly." $timer.ElapsedMilliseconds @($shotPath)
 } catch {
  Add-Result $Id "$Title launch, visible-window assertion, capture and shutdown" "FAIL" $_.Exception.Message $timer.ElapsedMilliseconds
 } finally {
  if($null -ne $owned) {
   $owned.Refresh()
   if(-not $owned.HasExited) {
    try {$q=Start-Process -FilePath $SubornoExePath -ArgumentList "--quit" -PassThru -Wait;if($q.ExitCode -ne 0 -or -not $owned.WaitForExit(8000)){Add-Result ($Id+"-CLEANUP") "$Title owned process cleanup" "FAIL" "Owned app process did not close cleanly."}} catch {Add-Result ($Id+"-CLEANUP") "$Title owned process cleanup" "FAIL" $_.Exception.Message}
   }
   $owned.Dispose()
  }
 }
}

function Classify-TrackedFile([string]$Path) {
 if($Path -match '^\.github/workflows/'){return @("CI workflow","Workflow syntax and exact-commit Actions run")}
 if($Path -match '^apps/desktop/'){return @("UI implementation","Native UI lifecycle, UIA, screenshot and feature interaction E2E")}
 if($Path -match '^apps/'){return @("Application source","Native build, lifecycle and feature tests")}
 if($Path -match '^src/core/'){return @("Production source","Unit, integration, differential, fuzz and real typing")}
 if($Path -match '^src/platform/windows/'){return @("Platform integration","Windows TSF/COM integration and real typing")}
 if($Path -match '^src/'){return @("Production source","Unit and integration tests")}
 if($Path -match '^tests/'){return @("Test source","Build and execute corresponding tests")}
 if($Path -match '^installer/'){return @("Installer","Fresh install, upgrade, uninstall and cleanup E2E")}
 if($Path -match '^resources/'){return @("Runtime resource","Resource loading and font/rendering verification")}
 if($Path -match '(^|/)CMakeLists\.txt$|^cmake/|^scripts/'){return @("Build configuration or script","Configure, build, script execution and CI validation")}
 if($Path -match '^docs/'){return @("Documentation","Path/link and behavior consistency review")}
 if($Path -match '(^|/)LICENSE|^LICENSE'){return @("License and notices","License and third-party notice review")}
 return @("Project metadata or other","Review according to file purpose")
}
function Export-Inventory {
 if(-not (Get-Command git -ErrorAction SilentlyContinue)){Add-Result "E2E-INVENTORY-001" "Tracked-file inventory" "BLOCKED" "git.exe unavailable.";return}
 $paths=@(& git -C $RepositoryRoot ls-files 2>$null)
 if($LASTEXITCODE -ne 0 -or -not $paths.Count){Add-Result "E2E-INVENTORY-001" "Tracked-file inventory" "BLOCKED" "git ls-files failed or returned no tracked files.";return}
 $rows=foreach($path in $paths){$map=Classify-TrackedFile $path;[pscustomobject]@{path=$path;classification=$map[0];verification_level=$map[1];individually_e2e_tested=$false}}
 $csv=Join-Path $ArtifactDirectory "coverage_inventory.csv";$json=Join-Path $ArtifactDirectory "coverage_inventory.json"
 $rows|Export-Csv -LiteralPath $csv -NoTypeInformation -Encoding UTF8;$rows|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $json -Encoding UTF8
 $groups=@($rows|Group-Object classification|ForEach-Object{"$($_.Name):$($_.Count)"}) -join ", "
 Add-Result "E2E-INVENTORY-001" "Tracked-file inventory" "PASS" "Inventoried $($rows.Count) tracked files ($groups); mapping is not a claim of individual E2E coverage." 0 @($csv,$json)
}
function Invoke-TypingE2E {
 $layouts=@("Borno Phonetic","Avro Phonetic","Khipro","National (Jatiyo)","Probhat")
 $checks=@(
  @{suffix="PROFILE";name="TSF active-profile query";pattern='^\[PASS\] TSF read-only query confirmed active profile: {0}\.$'},
  @{suffix="TOPBAR";name="Top Bar layout selection";pattern='^\[PASS\] Top Bar click selected {0}\.$'},
  @{suffix="NOTEPAD";name="Notepad real typing";pattern='^\[PASS\] Notepad \.txt - {0} -'},
  @{suffix="CHROME-INPUT";name="Chrome input real typing";pattern='^\[PASS\] chrome input - {0} -'},
  @{suffix="CHROME-TEXTAREA";name="Chrome textarea real typing";pattern='^\[PASS\] chrome textarea - {0} -'},
  @{suffix="EDGE-INPUT";name="Edge input real typing";pattern='^\[PASS\] MicrosoftEdge input - {0} -'},
  @{suffix="EDGE-TEXTAREA";name="Edge textarea real typing";pattern='^\[PASS\] MicrosoftEdge textarea - {0} -'},
  @{suffix="VSCODE";name="VS Code real typing";pattern='^\[PASS\] VS Code \.txt - {0} -'},
  @{suffix="TERMINAL";name="Windows Terminal real typing";pattern='^\[PASS\] Windows Terminal PowerShell input - {0} -'}
 )
 if(-not $RunTyping -or -not $script:DesktopReady) {
  foreach($layout in $layouts){foreach($check in $checks){$status=if($RunTyping){"BLOCKED"}else{"NOT RUN"};$detail=if($RunTyping){"No interactive Windows input desktop; physical key input is unavailable."}else{"RunTyping was not requested."};Add-Result ("E2E-TYPING-"+$layout.Replace(" ","-").ToUpperInvariant()+"-"+$check.suffix) ($layout+" / "+$check.name) $status $detail}}
  $runStatus=if($RunTyping){"BLOCKED"}else{"NOT RUN"};$runDetail=if($RunTyping){"No interactive input desktop."}else{"RunTyping was not requested."}
  Add-Result "E2E-TYPING-RUN" "Five-layout Top Bar real typing runner" $runStatus $runDetail;return
 }
 $logs=Join-Path $ArtifactDirectory "logs";$traces=Join-Path $ArtifactDirectory "traces"
 $report=Join-Path $logs "desktop-typing-report.txt";$progress=Join-Path $traces "desktop-typing-progress.log"
 $stdout=Join-Path $logs "desktop-typing.stdout.log";$stderr=Join-Path $logs "desktop-typing.stderr.log"
 $timer=[Diagnostics.Stopwatch]::StartNew();$code=1;$timedOut=$false
 try {
  $argsLine='-NoProfile -ExecutionPolicy Bypass -File "'+$TypingScriptPath+'" -UseTopbar -SubornoExePath "'+$SubornoExePath+'" -ProfileActivator "'+$ProfileActivatorPath+'" -ReportPath "'+$report+'" -ProgressLogPath "'+$progress+'"'
  $child=Start-Process -FilePath (Join-Path $env:SystemRoot "System32\WindowsPowerShell\v1.0\powershell.exe") -ArgumentList $argsLine -NoNewWindow -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
  $deadline=[DateTime]::UtcNow.AddMinutes($TypingTimeoutMinutes)
  while(-not $child.HasExited -and [DateTime]::UtcNow -lt $deadline){Start-Sleep -Seconds 3;$child.Refresh()}
  if(-not $child.HasExited){$timedOut=$true;& taskkill.exe /PID $child.Id /T /F|Out-File (Join-Path $logs "typing-timeout-cleanup.log") -Encoding UTF8;$code=124}else{$child.Refresh();$code=$child.ExitCode}
  $child.Dispose()
 } catch {$code=1;$_|Out-String|Set-Content -LiteralPath $stderr -Encoding UTF8}
 $content=if(Test-Path $report){[IO.File]::ReadAllText($report)}else{""}
 foreach($layout in $layouts){$escaped=[regex]::Escape($layout);foreach($check in $checks){
  $pattern=[string]::Format($check.pattern,$escaped)
  $found=[regex]::IsMatch($content,$pattern,[Text.RegularExpressions.RegexOptions]::Multiline -bor [Text.RegularExpressions.RegexOptions]::IgnoreCase)
  if($found){$status="PASS";$detail="Exact PASS record found in reused desktop-typing report."}
  elseif($code -ne 0){$status="NOT RUN";$detail="No PASS record before runner failure or timeout. Exit code $code."}
  else{$status="FAIL";$detail="Typing runner exited 0 but required PASS record is absent."}
  Add-Result ("E2E-TYPING-"+$layout.Replace(" ","-").ToUpperInvariant()+"-"+$check.suffix) ($layout+" / "+$check.name) $status $detail $timer.ElapsedMilliseconds @($report,$stdout,$stderr)
 }}
 $overall=if($code -eq 0){"PASS"}else{"FAIL"};$message=if($timedOut){"Typing E2E timed out after $TypingTimeoutMinutes minutes."}else{"Existing desktop typing script exit code: $code."}
 Add-Result "E2E-TYPING-RUN" "Five-layout Top Bar to desktop-app real typing" $overall $message $timer.ElapsedMilliseconds @($report,$progress,$stdout,$stderr)
}

function Add-NotRun {
 $items=@(
  @("E2E-TRAY-MENU-001","Tray menu every entry and keyboard navigation","Not yet automated by this harness."),
  @("E2E-TOPBAR-MENU-001","Top Bar tools and context menus","Top Bar layout selection is covered by existing typing script; all other entries are not exhaustively driven."),
  @("E2E-THEME-MATRIX-001","All theme states and visual baselines","Approved per-theme baselines and assertions are not yet defined."),
  @("E2E-LAYOUT-EDITOR-001","Layout Editor CRUD and validation","Create, reject, save, reload and restart persistence assertions are not yet automated."),
  @("E2E-SYNCTYPE-001","SyncType clipboard and offline behavior","Clipboard and deterministic offline assertions are not yet automated."),
  @("E2E-ABOUT-LICENSE-001","About, License and notices contents","Viewer content parity with repository files is not yet asserted."),
  @("E2E-OSK-KEYS-001","OSK per-key output in receiving app","OSK opens and is captured; per-key typing output is not asserted."),
  @("E2E-SETTINGS-CONTROLS-001","Every Settings control and persistence","Settings opens and is captured; each control mutation and restart persistence is not yet asserted."),
  @("E2E-DPI-001","100/125/150/200 percent DPI matrix","This runner does not change system display scale."),
  @("E2E-MULTIMONITOR-001","Multi-monitor placement","Only the present runner monitor topology is captured."),
  @("E2E-ACCESSIBILITY-ASSERTIONS-001","Per-control accessible names and keyboard focus order","UIA metadata is collected, but reviewed control-specific acceptance expectations are not defined."),
  @("E2E-INSTALL-UPGRADE-UNINSTALL-001","Installer report ingestion","Existing CI separately runs installer lifecycle checks; their logs are not ingested into this runner yet.")
 )
 foreach($item in $items){Add-Result $item[0] $item[1] "NOT RUN" $item[2]}
}

function Write-Reports {
 $states=@("PASS","FAIL","BLOCKED","SKIPPED","NOT RUN","IN PROGRESS");$counts=@{}
 foreach($state in $states){$counts[$state]=@($script:Results|Where-Object{$_.status -eq $state}).Count}
 $fails=$counts["FAIL"];$blocked=$counts["BLOCKED"];$notrun=$counts["NOT RUN"]
 if($fails -gt 0){$assessment="FAILED"}elseif($blocked -gt 0){$assessment="BLOCKED"}elseif($notrun -gt 0){$assessment="PARTIALLY VERIFIED"}else{$assessment="VERIFIED"}
 $summary=[pscustomobject]@{repository="jubayerhossaindev/banglaime";commit_sha=$CommitSha;generated_utc=[DateTime]::UtcNow.ToString("o");assessment=$assessment;counts=$counts;total=$script:Results.Count;results=@($script:Results);accessibility_gaps=@($script:Gaps)}
 $summary|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "report.json") -Encoding UTF8
 $md=[System.Collections.Generic.List[string]]::new()
 $md.Add("# Suborno Native E2E Report");$md.Add("");$md.Add("- Repository: jubayerhossaindev/banglaime");$md.Add("- Commit: $CommitSha");$md.Add("- Generated UTC: $($summary.generated_utc)");$md.Add("- Assessment: $assessment");$md.Add("- Total: $($summary.total)");$md.Add("");$md.Add("| Status | Count |");$md.Add("|---|---:|")
 foreach($state in $states){$md.Add("| $state | $($counts[$state]) |")}
 $md.Add("");$md.Add("| Test ID | Scenario | Status | Details |");$md.Add("|---|---|---|---|")
 foreach($result in $script:Results){$n=([string]$result.name).Replace("|","\|").Replace([string][char]10," ");$d=([string]$result.details).Replace("|","\|").Replace([string][char]10," ");$md.Add("| $($result.id) | $n | $($result.status) | $d |")}
 $md.Add("");$md.Add("NOT RUN, BLOCKED and SKIPPED are never counted as PASS. See coverage_inventory.csv for per-file verification mapping.")
 if($script:Gaps.Count){$md.Add("");$md.Add("## Accessibility observations");foreach($gap in $script:Gaps){$md.Add("- $($gap.window): $($gap.issue)")}}
 $md|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "report.md") -Encoding UTF8
 $xml=New-Object System.Xml.XmlDocument;$suite=$xml.CreateElement("testsuite");$suite.SetAttribute("name","Suborno.NativeE2E");$suite.SetAttribute("tests",[string]$summary.total);$suite.SetAttribute("failures",[string]$fails);$suite.SetAttribute("skipped",[string]($blocked+$counts["SKIPPED"]+$notrun+$counts["IN PROGRESS"]));$seconds=[double](@($script:Results|Measure-Object duration_ms -Sum)[0].Sum)/1000.0;$suite.SetAttribute("time",$seconds.ToString("0.000",[Globalization.CultureInfo]::InvariantCulture));$xml.AppendChild($suite)|Out-Null
 foreach($result in $script:Results){$case=$xml.CreateElement("testcase");$case.SetAttribute("classname","Suborno.NativeE2E");$case.SetAttribute("name",([string]$result.id+" "+[string]$result.name));$case.SetAttribute("time",([math]::Round($result.duration_ms/1000,3)).ToString("0.000",[Globalization.CultureInfo]::InvariantCulture));if($result.status -eq "FAIL"){$failure=$xml.CreateElement("failure");$failure.SetAttribute("message",[string]$result.details);$failure.InnerText=[string]$result.details;$case.AppendChild($failure)|Out-Null}elseif($result.status -ne "PASS"){$skip=$xml.CreateElement("skipped");$skip.SetAttribute("message",($result.status+": "+$result.details));$case.AppendChild($skip)|Out-Null};$suite.AppendChild($case)|Out-Null}
 $xml.Save((Join-Path $ArtifactDirectory "junit.xml"))
 $script:Events|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "traces/events.json") -Encoding UTF8
 $script:Gaps|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "accessibility_gaps.json") -Encoding UTF8
 $htmlRows=foreach($result in $script:Results){[pscustomobject]@{"Test ID"=$result.id;Scenario=$result.name;Status=$result.status;Details=$result.details;"Duration ms"=$result.duration_ms}}
 ($htmlRows|ConvertTo-Html -Title "Suborno Native E2E Report" -PreContent "<h1>Suborno Native E2E Report</h1><p>Assessment: $assessment | Commit: $CommitSha</p>")|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "index.html") -Encoding UTF8
 return [pscustomobject]@{assessment=$assessment;total=$summary.total;counts=$counts;failed=$fails;blocked=$blocked;not_run=$notrun}
}

Add-Event "runner-start" "Native Windows E2E runner started."
$preflight=if($script:DesktopReady){"PASS"}else{"BLOCKED"}
$preflightMessage=if($script:DesktopReady){"Interactive input desktop available; disposable-runner confirmation supplied."}else{"No interactive input desktop; visible UI and physical input are unavailable."}
Add-Result "E2E-ENV-001" "Interactive disposable Windows runner preflight" $preflight $preflightMessage
Export-Inventory
if($script:DesktopReady){
 Invoke-AppWindowScenario "E2E-APP-SETTINGS-001" "Suborno Settings" "--settings" "Suborno Settings" "settings-window.png"
 Invoke-AppWindowScenario "E2E-APP-OSK-001" "Suborno On-Screen Keyboard" "--osk" "Suborno On-Screen Keyboard" "osk-window.png"
}else{
 foreach($item in @(@("E2E-APP-SETTINGS-001","Settings window lifecycle"),@("E2E-APP-OSK-001","OSK window lifecycle"),@("E2E-APP-SETTINGS-UIA","Settings UIA tree"),@("E2E-APP-OSK-UIA","OSK UIA tree"),@("E2E-APP-SETTINGS-VISUAL","Settings screenshot"),@("E2E-APP-OSK-VISUAL","OSK screenshot"))){Add-Result $item[0] $item[1] "BLOCKED" "No interactive Windows input desktop."}
}
Invoke-TypingE2E
Add-NotRun
Add-Event "runner-finish" "Reports generated."
$final=Write-Reports
Write-Host "Assessment: $($final.assessment)"
Write-Host "Total: $($final.total); PASS=$($final.counts['PASS']); FAIL=$($final.counts['FAIL']); BLOCKED=$($final.counts['BLOCKED']); NOT RUN=$($final.counts['NOT RUN'])"
Write-Host "Artifacts: $ArtifactDirectory"
if($final.failed -gt 0){exit 1}
if($final.blocked -gt 0){exit 2}
exit 0
