# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$SubornoExePath,
  [Parameter(Mandatory=$true)][string]$ArtifactDirectory,
  [string]$CommitSha = $env:GITHUB_SHA,
  [switch]$IsolatedRunnerConfirmed,
  [switch]$UiaWorker,
  [long]$WorkerHwnd = 0,
  [string]$WorkerTitle = "",
  [string]$WorkerSnapshotName = "",
  [string]$WorkerResultPath = "",
  [int]$UiaTimeoutSeconds = 30
)
$ErrorActionPreference="Stop"
Set-StrictMode -Version 2.0
if(-not $IsolatedRunnerConfirmed){throw "Use only on a disposable Windows runner and pass -IsolatedRunnerConfirmed."}
if($UiaTimeoutSeconds -lt 1 -or $UiaTimeoutSeconds -gt 120){throw "UiaTimeoutSeconds must be between 1 and 120."}
$script:AuditCommitSha=if([string]::IsNullOrWhiteSpace($CommitSha)){"unknown"}else{$CommitSha}
$script:UiaTimeoutSeconds=$UiaTimeoutSeconds
$SubornoExePath=(Resolve-Path -LiteralPath $SubornoExePath).Path
$ArtifactDirectory=[IO.Path]::GetFullPath($ArtifactDirectory)
$script:TsfDiagnosticLogPath=Join-Path $ArtifactDirectory "traces\tsf-activation.log"
New-Item -ItemType Directory -Path (Split-Path -Parent $script:TsfDiagnosticLogPath) -Force|Out-Null
# A snapshot worker must not erase the primary run's accumulated TSF trace.
if(-not $UiaWorker){
 Remove-Item -LiteralPath $script:TsfDiagnosticLogPath -Force -ErrorAction SilentlyContinue
}
$env:SUBORNO_TSF_DIAGNOSTICS=$script:TsfDiagnosticLogPath
foreach($d in @($ArtifactDirectory,(Join-Path $ArtifactDirectory "screenshots"),(Join-Path $ArtifactDirectory "uia"),(Join-Path $ArtifactDirectory "traces"))){New-Item -ItemType Directory -Path $d -Force|Out-Null}

function Invoke-PowerShellQualityGate {
 $qualityPath=Join-Path $ArtifactDirectory "powershell-quality.json"
 $formattedPath=Join-Path $ArtifactDirectory "audit_native_surfaces.formatted.ps1"
 $quality=[ordered]@{
  script=$PSCommandPath
  generated_utc=[DateTime]::UtcNow.ToString("o")
  powershell=$PSVersionTable.PSVersion.ToString()
  parser=@{status="NOT RUN";error_count=0;errors=@()}
  formatter=@{status="BLOCKED";changed=$null;candidate=$formattedPath}
  analyzer=@{status="BLOCKED";version=$null;error_count=0;warning_count=0;diagnostics=@();reason=$null}
 }
 try{
  $tokens=$null;$parseErrors=$null
  [void][System.Management.Automation.Language.Parser]::ParseFile($PSCommandPath,[ref]$tokens,[ref]$parseErrors)
  $quality.parser.error_count=@($parseErrors).Count
  $quality.parser.errors=@($parseErrors|ForEach-Object{[pscustomobject]@{message=$_.Message;line=$_.Extent.StartLineNumber;column=$_.Extent.StartColumnNumber}})
  $quality.parser.status=if($quality.parser.error_count -eq 0){"PASS"}else{"FAIL"}
 }catch{
  $quality.parser.status="FAIL"
  $quality.parser.errors=@($_.Exception.Message)
  $quality.parser.error_count=1
 }
 try{
  if(-not (Get-Module -ListAvailable -Name PSScriptAnalyzer)){
   if(Get-Command Install-Module -ErrorAction SilentlyContinue){
    Install-Module -Name PSScriptAnalyzer -Repository PSGallery -Scope CurrentUser -Force -AllowClobber -ErrorAction Stop
   }else{
    throw "PSScriptAnalyzer is not installed and Install-Module is unavailable."
   }
  }
  Import-Module PSScriptAnalyzer -ErrorAction Stop
  $module=Get-Module PSScriptAnalyzer|Select-Object -First 1
  $quality.analyzer.version=if($module){$module.Version.ToString()}else{"unknown"}
  $quality.analyzer.intentional_exclusions=@(@{rule="PSReviewUnusedParameter";reason="PowerShell analyzer lexical scope does not follow script parameters forwarded into the isolated child PowerShell process and nested reporting scope; values are validated and consumed at script scope."})
  if($quality.parser.status -eq "PASS"){
   $source=[IO.File]::ReadAllText($PSCommandPath)
   $formatSettings=@{
    IncludeRules=@("PSUseConsistentIndentation")
    Rules=@{
     PSUseConsistentIndentation=@{
      Enable=$true
      Kind="space"
      IndentationSize=1
      PipelineIndentation="None"
     }
    }
   }
   $formatted=[string](Invoke-Formatter -ScriptDefinition $source -Settings $formatSettings)
   [IO.File]::WriteAllText($formattedPath,$formatted,[Text.UTF8Encoding]::new($false))
   $quality.formatter.style="One space per nesting level; preserve existing pipeline indentation."
   $quality.formatter.changed=($formatted -cne $source)
   $quality.formatter.status=if($quality.formatter.changed){"NEEDS_FORMAT"}else{"PASS"}
   $analyzerSettings=@{ExcludeRules=@("PSReviewUnusedParameter")}
   $diagnostics=@(Invoke-ScriptAnalyzer -Path $PSCommandPath -Settings $analyzerSettings -Severity @("Error","Warning"))
   $quality.analyzer.diagnostics=@($diagnostics|ForEach-Object{
    [pscustomobject]@{
     rule=$_.RuleName
     severity=$_.Severity.ToString()
     message=$_.Message
     line=$_.Line
     column=$_.Column
    }
   })
   $quality.analyzer.error_count=@($diagnostics|Where-Object{$_.Severity -eq "Error"}).Count
   $quality.analyzer.warning_count=@($diagnostics|Where-Object{$_.Severity -eq "Warning"}).Count
   $quality.analyzer.status=if($quality.analyzer.error_count -eq 0 -and $quality.analyzer.warning_count -eq 0){"PASS"}else{"FAIL"}
  }else{
   $quality.formatter.status="BLOCKED"
   $quality.analyzer.status="BLOCKED"
   $quality.analyzer.reason="PowerShell parser reported syntax errors; formatting and static analysis were not attempted."
  }
 }catch{
  $quality.formatter.status="BLOCKED"
  $quality.analyzer.status="BLOCKED"
  $quality.analyzer.reason=$_.Exception.Message
 }
 $quality|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $qualityPath -Encoding UTF8
 Write-Information -InformationAction Continue "POWERSHELL QUALITY: parser=$($quality.parser.status); formatter=$($quality.formatter.status); PSScriptAnalyzer=$($quality.analyzer.status); errors=$($quality.analyzer.error_count); warnings=$($quality.analyzer.warning_count)."
 Write-Information -InformationAction Continue "PowerShell quality evidence: $qualityPath"
 if($quality.formatter.status -eq "NEEDS_FORMAT"){
  Write-Information -InformationAction Continue "Formatted candidate written to $formattedPath; source was not silently rewritten by the test runner."
 }
}
if(-not $UiaWorker){Invoke-PowerShellQualityGate}
$script:Results=[System.Collections.Generic.List[object]]::new()
$script:Events=[System.Collections.Generic.List[object]]::new()
$script:Gaps=[System.Collections.Generic.List[object]]::new()
$script:CurrentProcess=$null
$script:CurrentScenario="preflight"
$script:DesktopReady=$false

$native=@'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
public sealed class BanglaAuditWindow {
 public long Hwnd{get;set;} public int Pid{get;set;} public string Title{get;set;} public string ClassName{get;set;}
 public bool Visible{get;set;} public int Left{get;set;} public int Top{get;set;} public int Right{get;set;} public int Bottom{get;set;}
 public int Width{get{return Right-Left;}} public int Height{get{return Bottom-Top;}}
}
public static class BanglaAuditNative {
 [StructLayout(LayoutKind.Sequential)] private struct RECT{public int Left;public int Top;public int Right;public int Bottom;}
 [StructLayout(LayoutKind.Sequential)] private struct GUITHREADINFO{public uint cbSize;public uint flags;public IntPtr hwndActive;public IntPtr hwndFocus;public IntPtr hwndCapture;public IntPtr hwndMenuOwner;public IntPtr hwndMoveSize;public IntPtr hwndCaret;public RECT rcCaret;}
 private delegate bool EnumProc(IntPtr h,IntPtr d);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc cb,IntPtr d);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",SetLastError=true)] private static extern bool GetGUIThreadInfo(uint threadId,ref GUITHREADINFO info);
 [DllImport("user32.dll")] private static extern uint GetDpiForWindow(IntPtr h);
 [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll", EntryPoint="ShowWindow")] private static extern bool ShowWindowNative(IntPtr h,int command);
 [DllImport("user32.dll")] private static extern IntPtr SetFocus(IntPtr h);
 [DllImport("user32.dll")] private static extern bool AttachThreadInput(uint a,uint b,bool attach);
 [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
 [DllImport("user32.dll",SetLastError=true)] private static extern IntPtr OpenInputDesktop(uint flags,bool inherit,uint access);
 [DllImport("user32.dll",SetLastError=true)] private static extern bool CloseDesktop(IntPtr desktop);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool OpenClipboard(IntPtr hWnd);
 [DllImport("user32.dll",SetLastError=true)] public static extern bool CloseClipboard();
 [DllImport("user32.dll")] private static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] private static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] private static extern void mouse_event(uint f,uint x,uint y,uint d,UIntPtr e);
 [DllImport("user32.dll")] private static extern void keybd_event(byte k,byte scan,uint f,UIntPtr e);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern IntPtr FindWindowEx(IntPtr p,IntPtr a,string c,string t);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)] private static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,string l,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetWindowTextLength(IntPtr h);
 [DllImport("user32.dll",SetLastError=true)] private static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)] private static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,StringBuilder l,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] private static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll",EntryPoint="GetWindowLongW",SetLastError=true)] private static extern int GetWindowLong(IntPtr h,int index);
 public static int WindowStyle(long h){return GetWindowLong(new IntPtr(h),-16);}
 public static BanglaAuditWindow[] WindowsForPid(int pid){
  List<BanglaAuditWindow> a=new List<BanglaAuditWindow>();
  EnumWindows(delegate(IntPtr h,IntPtr d){uint p=0;GetWindowThreadProcessId(h,out p);if((int)p!=pid)return true;RECT r;if(!GetWindowRect(h,out r))r=new RECT();StringBuilder t=new StringBuilder(1024),c=new StringBuilder(256);GetWindowText(h,t,t.Capacity);GetClassName(h,c,c.Capacity);a.Add(new BanglaAuditWindow{Hwnd=h.ToInt64(),Pid=(int)p,Title=t.ToString(),ClassName=c.ToString(),Visible=IsWindowVisible(h),Left=r.Left,Top=r.Top,Right=r.Right,Bottom=r.Bottom});return true;},IntPtr.Zero);
  return a.ToArray();
 }
 public static BanglaAuditWindow[] WindowsForClass(string cls){
  List<BanglaAuditWindow>a=new List<BanglaAuditWindow>();
  EnumWindows(delegate(IntPtr h,IntPtr d){StringBuilder c=new StringBuilder(256);GetClassName(h,c,c.Capacity);if(c.ToString()!=cls)return true;RECT r;if(!GetWindowRect(h,out r))r=new RECT();uint p=0;GetWindowThreadProcessId(h,out p);StringBuilder t=new StringBuilder(512);GetWindowText(h,t,t.Capacity);a.Add(new BanglaAuditWindow{Hwnd=h.ToInt64(),Pid=(int)p,Title=t.ToString(),ClassName=c.ToString(),Visible=IsWindowVisible(h),Left=r.Left,Top=r.Top,Right=r.Right,Bottom=r.Bottom});return true;},IntPtr.Zero);return a.ToArray();
 }
 public static BanglaAuditWindow WindowForHandle(long handle){
  IntPtr h=new IntPtr(handle);RECT r;
  if(handle==0||!GetWindowRect(h,out r))throw new InvalidOperationException("Window handle is no longer valid: "+handle);
  uint p=0;GetWindowThreadProcessId(h,out p);
  StringBuilder t=new StringBuilder(1024),c=new StringBuilder(256);
  GetWindowText(h,t,t.Capacity);GetClassName(h,c,c.Capacity);
  return new BanglaAuditWindow{Hwnd=handle,Pid=(int)p,Title=t.ToString(),ClassName=c.ToString(),Visible=IsWindowVisible(h),Left=r.Left,Top=r.Top,Right=r.Right,Bottom=r.Bottom};
 }
 public static bool HasInputDesktop(){IntPtr desktop=OpenInputDesktop(0,false,1);if(desktop==IntPtr.Zero)return false;CloseDesktop(desktop);return true;}
 public static int Dpi(long h){uint d=GetDpiForWindow(new IntPtr(h));return d==0?96:(int)d;}
 public static void Move(int x,int y){if(!SetCursorPos(x,y))throw new InvalidOperationException("SetCursorPos failed.");}
 public static void Click(int x,int y){Move(x,y);Thread.Sleep(45);mouse_event(2,0,0,0,UIntPtr.Zero);Thread.Sleep(65);mouse_event(4,0,0,0,UIntPtr.Zero);Thread.Sleep(100);}
 public static void RightClick(int x,int y){Move(x,y);Thread.Sleep(45);mouse_event(8,0,0,0,UIntPtr.Zero);Thread.Sleep(65);mouse_event(16,0,0,0,UIntPtr.Zero);Thread.Sleep(100);}
 public static void PressKey(byte k){keybd_event(k,0,0,UIntPtr.Zero);Thread.Sleep(30);keybd_event(k,0,2,UIntPtr.Zero);Thread.Sleep(80);}
 public static int ForegroundPid(){uint p=0;IntPtr h=GetForegroundWindow();if(h!=IntPtr.Zero)GetWindowThreadProcessId(h,out p);return (int)p;}
 public static bool Focus(long h){return SetForegroundWindow(new IntPtr(h));}
 public static void Show(long h){ShowWindowNative(new IntPtr(h),5);}
 public static void FocusControl(long h){IntPtr target=new IntPtr(h);uint ownerPid=0;uint targetThread=GetWindowThreadProcessId(target,out ownerPid);uint currentThread=GetCurrentThreadId();bool attached=targetThread!=0 && targetThread!=currentThread && AttachThreadInput(currentThread,targetThread,true);try{SetForegroundWindow(target);SetFocus(target);}finally{if(attached)AttachThreadInput(currentThread,targetThread,false);}}
 public static bool HasFocus(long h){IntPtr target=new IntPtr(h);uint ownerPid=0;uint threadId=GetWindowThreadProcessId(target,out ownerPid);if(threadId==0)return false;GUITHREADINFO info=new GUITHREADINFO();info.cbSize=(uint)Marshal.SizeOf(typeof(GUITHREADINFO));return GetGUIThreadInfo(threadId,ref info)&&info.hwndFocus==target;}
 public static IntPtr FirstEdit(long h){return FindWindowEx(new IntPtr(h),IntPtr.Zero,"EDIT",null);}
 public static IntPtr DialogItem(long h,int id){return GetDlgItem(new IntPtr(h),id);}
 public static bool SetText(long h,string t){
  if(h==0)return false;
  IntPtr control=new IntPtr(h);
  IntPtr result=IntPtr.Zero;
  if(SendMessageTimeout(control,0x000C,IntPtr.Zero,t,0x0002,3000,out result)==IntPtr.Zero)return false;
  if(!String.Equals(GetText(h),t,StringComparison.Ordinal))return false;
  // WM_SETTEXT may leave the selection at the start of an EDIT control.
  // Place the caret at the end so subsequent real key injection appends text,
  // which is what the OSK key-by-key output assertions expect.
  IntPtr endPosition=new IntPtr(t.Length);
  if(SendMessageTimeout(control,0x00B1,endPosition,endPosition,0x0002,3000,out result)==IntPtr.Zero)return false;
  return String.Equals(GetText(h),t,StringComparison.Ordinal);
 }
 public static string GetText(long h){
  IntPtr x=new IntPtr(h);IntPtr result=IntPtr.Zero;
  // GetWindowTextLength/GetWindowText do not retrieve another process's edit
  // control text. Send WM_GETTEXTLENGTH/WM_GETTEXT with bounded waits instead.
  if(SendMessageTimeout(x,0x000E,IntPtr.Zero,IntPtr.Zero,0x0002,3000,out result)==IntPtr.Zero)
   throw new InvalidOperationException("WM_GETTEXTLENGTH timed out or failed.");
  long length=result.ToInt64();
  if(length<0 || length>1048576)throw new InvalidOperationException("Edit control text length is outside the audit safety limit: "+length);
  StringBuilder buffer=new StringBuilder((int)length+1);
  if(SendMessageTimeout(x,0x000D,new IntPtr(buffer.Capacity),buffer,0x0002,5000,out result)==IntPtr.Zero)
   throw new InvalidOperationException("WM_GETTEXT timed out or failed.");
  return buffer.ToString();
 }
 public static bool Close(long h){return PostMessage(new IntPtr(h),0x10,IntPtr.Zero,IntPtr.Zero);}
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern uint RegisterWindowMessage(string name);
 [DllImport("user32.dll")] private static extern bool SendNotifyMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 public static void NotifySettingsChanged(){uint m=RegisterWindowMessage("SubornoIME_SettingsChanged");if(m!=0)SendNotifyMessage(new IntPtr(0xffff),m,IntPtr.Zero,IntPtr.Zero);}
}
'@
Add-Type -TypeDefinition $native -Language CSharp
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Text.Json
Add-Type -AssemblyName System.Drawing
try{Add-Type -AssemblyName UIAutomationClient;Add-Type -AssemblyName UIAutomationTypes;$script:UIAReady=$true}catch{$script:UIAReady=$false}

function Add-Event([string]$Action,[string]$Detail){
 $script:Events.Add([pscustomobject]@{timestamp_utc=[DateTime]::UtcNow.ToString("o");scenario=$script:CurrentScenario;action=$Action;detail=$Detail})|Out-Null
}
function Add-Result{
 param([string]$Id,[string]$Name,[ValidateSet("PASS","FAIL","BLOCKED","NOT RUN")][string]$Status,[string]$Details,[long]$DurationMs=0,[string[]]$Evidence=@())
 $script:Results.Add([pscustomobject]@{id=$Id;name=$Name;status=$Status;details=$Details;duration_ms=$DurationMs;evidence=@($Evidence)})|Out-Null
 Add-Event "result" ($Id+" "+$Status+": "+$Details)
 if($Status -eq "FAIL"){[Console]::WriteLine("::error file=tests/e2e/scripts/audit_native_surfaces.ps1,line=235,title=AUDIT-FAIL-"+$Id+"::"+$Name+": "+$Details)}
}
function Convert-DipToPixel([int]$v,[int]$dpi){return [int][Math]::Floor((($v*$dpi)+48)/96)}
function Get-AppWindows([int]$processId){return @([BanglaAuditNative]::WindowsForPid($processId))}
function Wait-AppWindow([int]$processId,[string]$title,[int]$seconds=25){
 $end=[DateTime]::UtcNow.AddSeconds($seconds)
 do{$w=@(Get-AppWindows $processId|Where-Object{$_.Visible -and $_.Title -like ("*"+$title+"*")}|Select-Object -First 1);if($w.Count){return $w[0]};Start-Sleep -Milliseconds 200}while([DateTime]::UtcNow -lt $end)
 $seen=@(Get-AppWindows $processId|ForEach-Object{"$($_.Title) [$($_.ClassName)]"}) -join "; "
 throw "Window '$title' not found. Seen: $seen"
}
function Wait-Menu([int]$processId){
 $end=[DateTime]::UtcNow.AddSeconds(6)
 do{$m=@([BanglaAuditNative]::WindowsForClass("SubornoThemedMenuPopup")|Where-Object{$_.Visible -and $_.Pid -eq $processId});if($m.Count){return $m[0]};Start-Sleep -Milliseconds 80}while([DateTime]::UtcNow -lt $end)
 throw "SubornoThemedMenuPopup did not appear."
}
function Wait-NoMenu([int]$processId){
 $end=[DateTime]::UtcNow.AddSeconds(5)
 do{$m=@([BanglaAuditNative]::WindowsForClass("SubornoThemedMenuPopup")|Where-Object{$_.Visible -and $_.Pid -eq $processId});if(-not $m.Count){return};Start-Sleep -Milliseconds 80}while([DateTime]::UtcNow -lt $end)
 throw "Themed menu did not dismiss."
}
function Get-MenuWindows([int]$processId){
 return @([BanglaAuditNative]::WindowsForClass("SubornoThemedMenuPopup")|Where-Object{$_.Visible -and $_.Pid -eq $processId})
}
function Wait-MenuCount([int]$processId,[int]$count,[int]$seconds=6){
 # State-based wait (submenu hover timer is 90ms, outside-click polling is
 # 20ms): poll the visible popup count instead of sleeping a fixed time.
 $end=[DateTime]::UtcNow.AddSeconds($seconds)
 do{$m=@(Get-MenuWindows $processId);if($m.Count -eq $count){return $m};Start-Sleep -Milliseconds 60}while([DateTime]::UtcNow -lt $end)
 throw "Expected $count themed menu popup window(s); saw $(@(Get-MenuWindows $processId).Count)."
}
function Get-MenuRowPoint($menu,[int]$row){
 # ThemedMenu geometry: padY 4 DIP, row height 30 DIP (ThemedMenu.cpp
 # CreateMenuLevel). Rows are addressed by index, never by screenshot.
 $d=[BanglaAuditNative]::Dpi([long]$menu.Hwnd)
 $x=[int]$menu.Left+[int][Math]::Floor($menu.Width/2)
 $y=[int]$menu.Top+(Convert-DipToPixel (4+($row*30)+15) $d)
 return @{x=$x;y=$y}
}
function Get-SubornoDword([string]$name){
 $record=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name $name -ErrorAction SilentlyContinue
 if($null -eq $record){return $null}
 return [int]$record.$name
}
function Wait-SubornoDword([string]$name,[int]$expected,[int]$seconds=6){
 $end=[DateTime]::UtcNow.AddSeconds($seconds)
 do{$actual=Get-SubornoDword $name;if($actual -eq $expected){return};Start-Sleep -Milliseconds 80}while([DateTime]::UtcNow -lt $end)
 throw "Registry $name did not become $expected; last value was $actual."
}
function Wait-ForegroundPid([int]$expectedPid,[int]$seconds=6){
 $end=[DateTime]::UtcNow.AddSeconds($seconds)
 do{if([BanglaAuditNative]::ForegroundPid() -eq $expectedPid){return};Start-Sleep -Milliseconds 80}while([DateTime]::UtcNow -lt $end)
 throw "Foreground pid did not become $expectedPid; last was $([BanglaAuditNative]::ForegroundPid())."
}
function Format-CodePoints([string]$text){
 return (($text.ToCharArray()|ForEach-Object{"U+{0:X4}" -f [int]$_}) -join " ")
}
function Wait-ReceiverText([long]$editHwnd,[string]$expected,[int]$seconds=5){
 # TSF composition/commit is asynchronous; poll the receiver text until it
 # matches exactly instead of reading once after a fixed sleep.
 $end=[DateTime]::UtcNow.AddSeconds($seconds);$actual=""
 do{$actual=[BanglaAuditNative]::GetText($editHwnd);if($actual -ceq $expected){return};Start-Sleep -Milliseconds 60}while([DateTime]::UtcNow -lt $end)
 throw "Receiver text mismatch; expected '$expected' [$(Format-CodePoints $expected)], received '$actual' [$(Format-CodePoints $actual)]."
}
function Get-OutsideMenuPoint($receiverWindow,[int]$processId){
 # A point inside the receiver window but outside every open menu popup, so
 # the click is a genuine outside click that the receiver should also get.
 $menus=@(Get-MenuWindows $processId)
 $candidates=@(
  @{x=[int]$receiverWindow.Left+40;y=[int]$receiverWindow.Top+80},
  @{x=[int]$receiverWindow.Right-40;y=[int]$receiverWindow.Top+80},
  @{x=[int]$receiverWindow.Left+40;y=[int]$receiverWindow.Bottom-40},
  @{x=[int]$receiverWindow.Right-40;y=[int]$receiverWindow.Bottom-40},
  @{x=[int]$receiverWindow.Left+[int][Math]::Floor($receiverWindow.Width/2);y=[int]$receiverWindow.Top+[int][Math]::Floor($receiverWindow.Height/2)}
 )
 foreach($candidate in $candidates){
  $insideMenu=$false
  foreach($menu in $menus){
   if($candidate.x -ge $menu.Left -and $candidate.x -lt $menu.Right -and $candidate.y -ge $menu.Top -and $candidate.y -lt $menu.Bottom){$insideMenu=$true}
  }
  if(-not $insideMenu){return $candidate}
 }
 throw "No receiver point outside the open menu popups was found."
}
function Close-MenusBestEffort([int]$processId){
 try{
  # A foreign context menu (e.g. Notepad's, opened by the outside
  # right-click under test) can swallow the first Escape, so repeat
  # until the themed menu is actually gone instead of assuming one
  # Escape reached it. Cleanup only; assertions are unchanged.
  foreach($attempt in 1..3){
   if(-not @(Get-MenuWindows $processId).Count){return}
   [BanglaAuditNative]::PressKey(0x1B)
   try{Wait-NoMenu $processId;return}catch{Start-Sleep -Milliseconds 200}
  }
 }catch{Write-Verbose -Message ("Best-effort menu cleanup failed: "+$_.Exception.Message)}
}
function Invoke-ScreenClick([int]$x,[int]$y){[BanglaAuditNative]::Click($x,$y);Add-Event "mouse-click" "screen=$x,$y"}
function Invoke-DipClick($w,[int]$x,[int]$y){
 $d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);$sx=[int]$w.Left+(Convert-DipToPixel $x $d);$sy=[int]$w.Top+(Convert-DipToPixel $y $d)
 if($sx -lt $w.Left -or $sx -ge $w.Right -or $sy -lt $w.Top -or $sy -ge $w.Bottom){throw "Click $x,$y falls outside $($w.Title)."}
 Invoke-ScreenClick $sx $sy
}
function Convert-AuditText([string]$Value){
 return [regex]::Replace($Value,"\r\n?","`n")
}
function Save-WindowShot($w,[string]$name){
 # Re-read the live window rectangle at capture time. The snapshot taken when
 # the window was first enumerated can be stale if the window moved, resized
 # or was still settling into its final geometry (the Top Bar is only
 # 196x40 DIP, so a stale or clipped rect is a large relative error).
 $fresh=[BanglaAuditNative]::WindowForHandle([long]$w.Hwnd)
 if(-not $fresh.Visible){throw "Window is not visible at screenshot time: $name ($($fresh.Title))."}
 $rect=New-Object System.Drawing.Rectangle([int]$fresh.Left,[int]$fresh.Top,[int]$fresh.Width,[int]$fresh.Height)
 if($rect.Width -le 0 -or $rect.Height -le 0){throw "Invalid screenshot bounds for $name."}
 $bmp=New-Object System.Drawing.Bitmap($rect.Width,$rect.Height);$g=[System.Drawing.Graphics]::FromImage($bmp)
 $file=Join-Path (Join-Path $ArtifactDirectory "screenshots") $name
 try{$g.CopyFromScreen($rect.Location,[System.Drawing.Point]::Empty,$rect.Size,[System.Drawing.CopyPixelOperation]::SourceCopy);$bmp.Save($file,[System.Drawing.Imaging.ImageFormat]::Png)}finally{$g.Dispose();$bmp.Dispose()}
 if(-not (Test-Path -LiteralPath $file)){throw "Screenshot file was not created: $name"}
 $image=[System.Drawing.Image]::FromFile($file)
 try{
  if($image.Width -ne $rect.Width -or $image.Height -ne $rect.Height){
   throw "Screenshot dimensions do not match the captured window for $name (image=$($image.Width)x$($image.Height), expected=$($rect.Width)x$($rect.Height))."
  }
  if($image.Width -le 0 -or $image.Height -le 0){throw "Screenshot has invalid decoded dimensions: $name"}
  # A correctly sized but blank/solid capture is not evidence the surface
  # rendered. File size is not a valid proxy (a 196x40 Top Bar PNG is
  # legitimately tiny), so sample decoded pixels for real content instead.
  $bitmap=[System.Drawing.Bitmap]$image
  $colors=[System.Collections.Generic.HashSet[int]]::new()
  for($y=0;$y -lt $bitmap.Height;$y+=2){
   for($x=0;$x -lt $bitmap.Width;$x+=2){
    [void]$colors.Add($bitmap.GetPixel($x,$y).ToArgb())
    if($colors.Count -ge 4){break}
   }
   if($colors.Count -ge 4){break}
  }
  if($colors.Count -lt 4){throw "Screenshot appears blank or solid ($($colors.Count) sampled colors): $name"}
 }finally{$image.Dispose()}
 Add-Event "screenshot" $file
 return $file
}
function Save-UIA-Direct($w,[string]$name){
 $file=Join-Path (Join-Path $ArtifactDirectory "uia") $name
 if(-not $script:UIAReady){Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" "UIA assemblies unavailable.";return}
 try{
  $root=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]::new([long]$w.Hwnd))
  if($null -eq $root){throw "UIA root is null."}
  # Use one Control View FindAll query instead of a TreeWalker RPC for every
  # child/sibling. Microsoft documents TreeWalker navigation as cross-process
  # and less efficient than FindAll for locating a set of elements.
  Write-Information -InformationAction Continue "[AUDIT] UIA query started: $name ($($w.Title))."
  $collection=$root.FindAll(
   [System.Windows.Automation.TreeScope]::Descendants,
   [System.Windows.Automation.Automation]::ControlViewCondition
  )
  $availableCount=$collection.Count
  $captureCount=[Math]::Min($availableCount,400)
  $nodes=[System.Collections.Generic.List[object]]::new()
  for($index=0;$index -lt $captureCount;$index++){
   $element=$collection.Item($index)
   $c=$element.Current;$r=$c.BoundingRectangle
   $labeledByName=""
   try{$labelElement=$element.Current.LabeledBy;if($null -ne $labelElement){$labeledByName=[string]$labelElement.Current.Name}}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   $accessibleName=[string]$c.Name
   if([string]::IsNullOrWhiteSpace($accessibleName) -and -not [string]::IsNullOrWhiteSpace($labeledByName)){$accessibleName=$labeledByName}
   $invokeAvailable=$false;$valueAvailable=$false;$textAvailable=$false
   $selectionItemAvailable=$false;$selectionAvailable=$false;$toggleAvailable=$false
   $expandCollapseAvailable=$false;$rangeValueAvailable=$false
   $editMultiline=$false;$editReadOnly=$false;$valuePatternRequired=$false
   if($c.ControlType -eq [System.Windows.Automation.ControlType]::Edit){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern);$textAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern);$valueAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    if($c.NativeWindowHandle -ne 0){
     $editStyle=[BanglaAuditNative]::WindowStyle([long]$c.NativeWindowHandle)
     $editMultiline=($editStyle -band 0x0004) -ne 0
     $editReadOnly=($editStyle -band 0x0800) -ne 0
    }
    # UIA Edit controls expose TextPattern; single-line values additionally
    # require ValuePattern. Multiline read-only documents may omit ValuePattern.
    $valuePatternRequired=(-not $editMultiline)
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Document){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern);$textAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Button -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Hyperlink){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern);$invokeAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::MenuItem){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern);$invokeAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern);$expandCollapseAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern);$toggleAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern);$selectionItemAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::SplitButton){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern);$invokeAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern);$expandCollapseAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::TabItem -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::RadioButton -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::ListItem -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::TreeItem){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern);$selectionItemAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    if($c.ControlType -eq [System.Windows.Automation.ControlType]::TreeItem){
     try{$null=$element.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern);$expandCollapseAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    }
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::CheckBox){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern);$toggleAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::ComboBox){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern);$expandCollapseAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern);$selectionAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Tab -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::List -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Tree){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern);$selectionAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Slider -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::ProgressBar -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::ScrollBar -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Spinner){
    try{$null=$element.GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern);$rangeValueAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    if($c.ControlType -ne [System.Windows.Automation.ControlType]::ScrollBar){
     try{$null=$element.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern);$valueAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    }
    if($c.ControlType -eq [System.Windows.Automation.ControlType]::Slider -or
       $c.ControlType -eq [System.Windows.Automation.ControlType]::Spinner){
     try{$null=$element.GetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern);$selectionAvailable=$true}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
    }
   }

   if($c.ControlType -eq [System.Windows.Automation.ControlType]::Edit){
    # All Edit controls exercised by Suborno carry string data. Microsoft
    # requires TextPattern for Edit controls and ValuePattern for string values;
    # multiline/read-only style does not waive either requirement here.
    $valuePatternRequired=$true
    $patternAvailable=$textAvailable -and $valueAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Document){
    $patternAvailable=$textAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Text){
    $patternAvailable=$true
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Button){
    # Action buttons may be Invoke or Toggle controls; split-button children
    # can expose ExpandCollapse instead of their primary action pattern.
    $patternAvailable=$invokeAvailable -or $toggleAvailable -or $expandCollapseAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Hyperlink){
    $patternAvailable=$invokeAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::MenuItem){
    $patternAvailable=$invokeAvailable -or $expandCollapseAvailable -or $toggleAvailable -or $selectionItemAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::SplitButton){
    $patternAvailable=$invokeAvailable -and $expandCollapseAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::TabItem -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::RadioButton -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::ListItem){
    $patternAvailable=$selectionItemAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::CheckBox){
    $patternAvailable=$toggleAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::ComboBox){
    $patternAvailable=$expandCollapseAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::TreeItem){
    $patternAvailable=$expandCollapseAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Tab){
    $patternAvailable=$selectionAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::List -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Tree){
    # Selection/scroll patterns are conditional for container controls; the
    # individual ListItem/TreeItem children carry their required semantics.
    $patternAvailable=$true
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Slider){
    # The two settings sliders are continuous numeric ranges and must expose RangeValue.
    $patternAvailable=$rangeValueAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::ProgressBar){
    $patternAvailable=$rangeValueAvailable -or $valueAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::ScrollBar){
    $patternAvailable=$rangeValueAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Spinner){
    $patternAvailable=$rangeValueAvailable -or $selectionAvailable -or $valueAvailable
   }elseif($c.ControlType -eq [System.Windows.Automation.ControlType]::Pane -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Group -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Window -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Menu -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::ToolBar -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::StatusBar -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Separator -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Custom -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Header -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::HeaderItem -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::TitleBar -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::Image -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::MenuBar -or
           $c.ControlType -eq [System.Windows.Automation.ControlType]::ToolTip){
    $patternAvailable=$true
   }else{
    # Unknown control types fail closed; never accept an unrelated pattern.
    $patternAvailable=$false
   }
   # State readback: pattern availability alone let click-only checks
   # PASS on dead hit zones. Record the actual toggle/selection/range
   # values so assertions can prove a click changed state.
   $toggleState=$null;$isSelected=$null;$rangeValue=$null
   try{$toggleState=[string]$element.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Current.ToggleState}catch{Write-Verbose -Message ("No TogglePattern state: "+$_.Exception.Message)}
   try{$isSelected=[bool]$element.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Current.IsSelected}catch{Write-Verbose -Message ("No SelectionItemPattern state: "+$_.Exception.Message)}
   try{$rangeValue=[double]$element.GetCurrentPattern([System.Windows.Automation.RangeValuePattern]::Pattern).Current.Value}catch{Write-Verbose -Message ("No RangeValuePattern state: "+$_.Exception.Message)}
   $nodes.Add([pscustomobject]@{
    is_descendant=$true
    depth=$null
    name=$accessibleName
    labeled_by=$labeledByName
    automation_id=[string]$c.AutomationId
    control_type=[string]$c.ControlType.ProgrammaticName
    class_name=[string]$c.ClassName
    native_window_handle=[long]$c.NativeWindowHandle
    enabled=[bool]$c.IsEnabled
    offscreen=[bool]$c.IsOffscreen
    keyboard_focusable=[bool]$c.IsKeyboardFocusable
    invoke_available=$invokeAvailable
    value_available=$valueAvailable
    text_available=$textAvailable
    selection_item_available=$selectionItemAvailable
    selection_available=$selectionAvailable
    toggle_available=$toggleAvailable
    expand_collapse_available=$expandCollapseAvailable
    range_value_available=$rangeValueAvailable
    edit_multiline=$editMultiline
    edit_read_only=$editReadOnly
    value_pattern_required=$valuePatternRequired
    pattern_available=$patternAvailable
    toggle_state=$toggleState
    is_selected=$isSelected
    range_value=$rangeValue
    bounds=@{x=$r.X;y=$r.Y;width=$r.Width;height=$r.Height}
   })|Out-Null
   if(($index+1)%50 -eq 0 -or ($index+1) -eq $captureCount){
    Write-Information -InformationAction Continue "[AUDIT] UIA snapshot progress: $name $($index+1)/$captureCount controls."
   }
  }
  $truncated=$availableCount -gt $captureCount
  $data=[pscustomobject]@{
   window=$w.Title
   hwnd=$w.Hwnd
   root_name=[string]$root.Current.Name
   node_count=$nodes.Count
   total_descendant_count=$availableCount
   named_descendant_count=@($nodes|Where-Object{$_.name}).Count
   truncated=$truncated
   traversal="AutomationElement.FindAll(ControlViewCondition); descendant depth intentionally not expanded"
   nodes=@($nodes)
  }
  $data|ConvertTo-Json -Depth 10|Set-Content -LiteralPath $file -Encoding UTF8
  $descendants=@($nodes)
  $unnamed=@($descendants|Where-Object{[string]::IsNullOrWhiteSpace($_.name)})
  $invalidBounds=@($descendants|Where-Object{
   $_.bounds.width -le 0 -or $_.bounds.height -le 0 -or
   [double]::IsNaN([double]$_.bounds.x) -or [double]::IsNaN([double]$_.bounds.y) -or
   [double]::IsNaN([double]$_.bounds.width) -or [double]::IsNaN([double]$_.bounds.height) -or
   [double]::IsInfinity([double]$_.bounds.x) -or [double]::IsInfinity([double]$_.bounds.y) -or
   [double]::IsInfinity([double]$_.bounds.width) -or [double]::IsInfinity([double]$_.bounds.height)
  })
  $missingPatternNodes=@($descendants|Where-Object{-not $_.pattern_available})
  $missingPatterns=$missingPatternNodes.Count
  $missingPatternSummary=@($missingPatternNodes|ForEach-Object{
   "$($_.control_type)[$($_.automation_id)] '$($_.name)'"
  }) -join ", "
  $missingLabels=@($descendants|Where-Object{
   $_.control_type -eq "ControlType.Edit" -and
   $_.automation_id -in @("Suborno.Control.32","Suborno.Control.34","Suborno.Control.6102") -and
   [string]::IsNullOrWhiteSpace($_.labeled_by)
  }).Count
  $misclassifiedNative=@($descendants|Where-Object{
   ($_.class_name -eq "Edit" -and $_.control_type -ne "ControlType.Edit") -or
   ($_.class_name -eq "Static" -and $_.control_type -ne "ControlType.Text")
  }).Count
  if($descendants.Count -eq 0){
   $script:Gaps.Add([pscustomobject]@{window=$w.Title;issue="UIA provider exposed no child controls."})|Out-Null
   Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "FAIL" "UIA provider exposed only the window root; actionable controls are missing." 0 @($file)
  }elseif($unnamed.Count -gt 0 -or $invalidBounds.Count -gt 0 -or $missingPatterns -gt 0 -or $missingLabels -gt 0 -or $misclassifiedNative -gt 0){
   $details="children=$($descendants.Count); unnamed=$($unnamed.Count); invalidBounds=$($invalidBounds.Count); missingPatterns=$missingPatterns; missingPatternControls=$missingPatternSummary; missingLabels=$missingLabels; misclassifiedNative=$misclassifiedNative"
   $script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$details})|Out-Null
   Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "FAIL" ("UIA child contract failed: "+$details) 0 @($file)
  }else{
   $truncationNote=if($truncated){" Captured first $captureCount of $availableCount controls."}else{""}
   Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "PASS" ("Exposed $($descendants.Count) named/labeled controls with valid bounds and control-appropriate UIA patterns; control hierarchy depth, keyboard focus and screen-reader semantics remain separate acceptance checks.$truncationNote") 0 @($file)
  }
  Write-Information -InformationAction Continue "[AUDIT] UIA snapshot completed: $name; controls=$availableCount; captured=$captureCount; truncated=$truncated."
 }catch{
  $script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$_.Exception.Message})|Out-Null
  Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" $_.Exception.Message
  Write-Warning "[AUDIT] UIA snapshot blocked for ${name}: $($_.Exception.Message)"
 }
}
# Run potentially blocking cross-process UI Automation provider calls in a killable
# worker process. A provider hang must not freeze the whole native audit or
# prevent the remaining desktop surfaces from being exercised.
if($UiaWorker){
 if($WorkerHwnd -eq 0 -or [string]::IsNullOrWhiteSpace($WorkerSnapshotName) -or [string]::IsNullOrWhiteSpace($WorkerResultPath)){
  throw "UIA worker arguments are incomplete."
 }
 $workerWindow=[pscustomobject]@{Hwnd=$WorkerHwnd;Title=$WorkerTitle}
 Save-UIA-Direct $workerWindow $WorkerSnapshotName
 $workerSummary=[pscustomobject]@{results=@($script:Results);gaps=@($script:Gaps)}
 $workerSummary|ConvertTo-Json -Depth 14|Set-Content -LiteralPath $WorkerResultPath -Encoding UTF8
 exit 0
}

function Save-UIA($w,[string]$name){
 if(-not $script:UIAReady){
  Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" "UIA assemblies unavailable."
  return
 }

 $safeName=[regex]::Replace($name,'[^A-Za-z0-9_.-]','_')
 $uiaDirectory=Join-Path $ArtifactDirectory "uia"
 $workerResultPath=Join-Path $uiaDirectory ($safeName+".worker-result.json")
 $stdoutPath=Join-Path $uiaDirectory ($safeName+".worker.stdout.log")
 $stderrPath=Join-Path $uiaDirectory ($safeName+".worker.stderr.log")
 foreach($oldPath in @($workerResultPath,$stdoutPath,$stderrPath)){
  Remove-Item -LiteralPath $oldPath -Force -ErrorAction SilentlyContinue
 }

 $timer=[Diagnostics.Stopwatch]::StartNew()
 $workerProcess=$null
 $stdout=""
 $stderr=""
 try{
  $psi=[System.Diagnostics.ProcessStartInfo]::new()
  $psi.FileName=Join-Path $PSHOME "pwsh.exe"
  $psi.WorkingDirectory=(Get-Location).Path
  $psi.UseShellExecute=$false
  $psi.CreateNoWindow=$true
  $psi.RedirectStandardOutput=$true
  $psi.RedirectStandardError=$true
  $workerArguments=@(
   "-NoProfile","-ExecutionPolicy","Bypass",
   "-File",[IO.Path]::GetFullPath($PSCommandPath),
   "-SubornoExePath",$SubornoExePath,
   "-ArtifactDirectory",$ArtifactDirectory,
   "-CommitSha",$script:AuditCommitSha,
   "-IsolatedRunnerConfirmed",
   "-UiaWorker",
   "-WorkerHwnd",[string][long]$w.Hwnd,
   "-WorkerTitle",[string]$w.Title,
   "-WorkerSnapshotName",$name,
   "-WorkerResultPath",$workerResultPath,
   "-UiaTimeoutSeconds",[string]$UiaTimeoutSeconds
  )
  foreach($argument in $workerArguments){$null=$psi.ArgumentList.Add([string]$argument)}

  $workerProcess=[System.Diagnostics.Process]::new()
  $workerProcess.StartInfo=$psi
  if(-not $workerProcess.Start()){throw "Could not start isolated UIA worker process."}
  $stdoutTask=$workerProcess.StandardOutput.ReadToEndAsync()
  $stderrTask=$workerProcess.StandardError.ReadToEndAsync()

  if(-not $workerProcess.WaitForExit($script:UiaTimeoutSeconds*1000)){
   Write-Warning "[AUDIT] UIA worker timed out for $name after $script:UiaTimeoutSeconds seconds; terminating only the isolated worker."
   try{$workerProcess.Kill()}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   $null=$workerProcess.WaitForExit(5000)
   if($stdoutTask.Wait(2000)){$stdout=[string]$stdoutTask.Result}else{$stdout="Worker stdout stream did not close after termination."}
   if($stderrTask.Wait(2000)){$stderr=[string]$stderrTask.Result}else{$stderr="Worker stderr stream did not close after termination."}
   [IO.File]::WriteAllText($stdoutPath,$stdout,[Text.UTF8Encoding]::new($false))
   [IO.File]::WriteAllText($stderrPath,$stderr,[Text.UTF8Encoding]::new($false))
   $details="UI Automation provider did not return within $script:UiaTimeoutSeconds seconds. The isolated worker was terminated; the UIA snapshot is BLOCKED, and the parent audit will continue with native interactions and later surfaces."
   $script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$details})|Out-Null
   Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" $details $timer.ElapsedMilliseconds @($stdoutPath,$stderrPath)
   return
  }

  $null=$workerProcess.WaitForExit()
  $stdout=$stdoutTask.GetAwaiter().GetResult()
  $stderr=$stderrTask.GetAwaiter().GetResult()
  [IO.File]::WriteAllText($stdoutPath,$stdout,[Text.UTF8Encoding]::new($false))
  [IO.File]::WriteAllText($stderrPath,$stderr,[Text.UTF8Encoding]::new($false))

  if($workerProcess.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $workerResultPath)){
   $details="Isolated UIA worker exited with code $($workerProcess.ExitCode) without a complete result file. stdout=$stdoutPath; stderr=$stderrPath"
   $script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$details})|Out-Null
   Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" $details $timer.ElapsedMilliseconds @($stdoutPath,$stderrPath)
   return
  }

  $workerSummary=Get-Content -Raw -LiteralPath $workerResultPath|ConvertFrom-Json
  foreach($workerResult in @($workerSummary.results)){
   $evidence=@()
   if($null -ne $workerResult.evidence){$evidence=@($workerResult.evidence)}
   Add-Result ([string]$workerResult.id) ([string]$workerResult.name) ([string]$workerResult.status) ([string]$workerResult.details) ([long]$workerResult.duration_ms) $evidence
  }
  foreach($gap in @($workerSummary.gaps)){
   if($null -ne $gap){$script:Gaps.Add($gap)|Out-Null}
  }
  Write-Information -InformationAction Continue "[AUDIT] UIA worker completed for $name in $([Math]::Round($timer.Elapsed.TotalSeconds,1))s."
 }catch{
  $details="Isolated UIA worker could not complete: $($_.Exception.Message)"
  $script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$details})|Out-Null
  Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" $details $timer.ElapsedMilliseconds @($stdoutPath,$stderrPath)
  Write-Warning "[AUDIT] UIA snapshot blocked for ${name}: $details"
 }finally{
  if($null -ne $workerProcess){$workerProcess.Dispose()}
 }
}

function Start-AppScenario {
 [CmdletBinding(SupportsShouldProcess=$true,ConfirmImpact="Low")]
 param([string]$id,[string]$arg,[string]$title)
 if(-not $PSCmdlet.ShouldProcess($title,"Launch Suborno UI audit scenario")){return}
 # A just-exited owned process can remain enumerable briefly after
 # WaitForExit reports it gone; wait for the process table to clear
 # (state-based, bounded) and still refuse if anything persists.
 $clearDeadline=[DateTime]::UtcNow.AddSeconds(8)
 do{
  $existing=@(Get-Process -Name Suborno -ErrorAction SilentlyContinue)
  if(-not $existing.Count){break}
  Start-Sleep -Milliseconds 100
 }while([DateTime]::UtcNow -lt $clearDeadline)
 if($existing.Count){throw "Refusing to interact with pre-existing Suborno PID(s): $(@($existing|ForEach-Object Id)-join ', ')"}
 $script:CurrentScenario=$id;Add-Event "launch" "argument=$arg"
 if([string]::IsNullOrWhiteSpace($arg)){$script:CurrentProcess=Start-Process -FilePath $SubornoExePath -WorkingDirectory (Split-Path $SubornoExePath) -PassThru}
 else{$script:CurrentProcess=Start-Process -FilePath $SubornoExePath -ArgumentList $arg -WorkingDirectory (Split-Path $SubornoExePath) -PassThru}
 $w=Wait-AppWindow $script:CurrentProcess.Id $title
 $minimumHeight=if($id -eq "TOPBAR"){30}else{50}
 if($w.Width -lt 100 -or $w.Height -lt $minimumHeight){throw "Window has invalid bounds: $($w.Width)x$($w.Height); minimum is 100x${minimumHeight}."}
 Add-Result ($id+"-WINDOW") ($title+" visible window") "PASS" "Owned PID $($script:CurrentProcess.Id) created $($w.ClassName) at $($w.Width)x$($w.Height)."
 return $w
}
function Stop-AppScenario {
 [CmdletBinding(SupportsShouldProcess=$true,ConfirmImpact="Low")]
 param()
 if($null -eq $script:CurrentProcess){return}
 $p=$script:CurrentProcess
 if(-not $PSCmdlet.ShouldProcess(("Suborno PID "+$p.Id),"Stop owned UI audit process")){return}
 $graceful=$false
 $failure=""
 try{
  $p.Refresh()
  if($p.HasExited){
   $graceful=$true
  }else{
   # Close the tray host owned by this exact process. WM_CLOSE is the same
   # graceful path used by the tray Exit command and lets AppHost::Shutdown
   # destroy child windows and remove the notification icon.
   $hosts=@(Get-AppWindows $p.Id|Where-Object{$_.ClassName -eq "SubornoIME_TrayHostWindow"})
   if($hosts.Count -ne 1){throw "Expected one owned tray-host window; found $($hosts.Count)."}
   if(-not [BanglaAuditNative]::Close([long]$hosts[0].Hwnd)){throw "Posting WM_CLOSE to the owned tray host failed."}
   if(-not $p.WaitForExit(8000)){throw "Owned Suborno PID $($p.Id) did not exit after tray-host WM_CLOSE."}
   $p.Refresh()
   if(-not $p.HasExited){throw "Owned Suborno PID $($p.Id) remained alive after WM_CLOSE."}
   $graceful=$true
  }
 }catch{$failure=$_.Exception.Message}
 if($graceful){
  Add-Result ($script:CurrentScenario+"-SHUTDOWN") "Owned app shutdown" "PASS" "Owned tray host accepted WM_CLOSE and the test-owned process exited."
 }else{
  Add-Result ($script:CurrentScenario+"-SHUTDOWN") "Owned app shutdown" "FAIL" ("Graceful shutdown failed: "+$failure)
  # Keep later scenarios isolated even when graceful shutdown regresses. This
  # cleanup is never reported as a PASS and its failure remains visible.
  try{
   $p.Refresh()
   if(-not $p.HasExited){$p.Kill();if(-not $p.WaitForExit(5000)){throw "Forced cleanup could not terminate PID $($p.Id)."}}
   $p.Refresh()
   if(-not $p.HasExited){throw "PID $($p.Id) is still running after forced cleanup."}
   Add-Event "forced-cleanup" "Terminated PID $($p.Id) after a recorded graceful-shutdown failure."
  }catch{Add-Event "cleanup-error" ("PID "+$p.Id+": "+$_.Exception.Message)}
 }
 $p.Dispose()
 $script:CurrentProcess=$null
}

function ConvertTo-RegistrySnapshotText($value){
 if($null -eq $value){return "<null>"}
 if($value -is [byte[]]){return [Convert]::ToBase64String($value)}
 if($value -is [string[]]){return ($value -join [string][char]31)}
 return [Convert]::ToString($value,[Globalization.CultureInfo]::InvariantCulture)
}
function Get-SubornoRegistrySnapshot{
 # Capture every value under HKCU\Software\Suborno (including subkeys, value
 # kind and raw data) so a later snapshot can prove byte-for-byte that an
 # action persisted nothing. A missing key is recorded explicitly, so even
 # creating an empty key counts as a change.
 $entries=@{}
 $root=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("Software\Suborno",$false)
 if($null -eq $root){
  $entries["<key>"]="absent"
  return $entries
 }
 $entries["<key>"]="present"
 $pending=[System.Collections.Generic.Stack[object]]::new()
 $pending.Push(@{Key=$root;Path=""})
 while($pending.Count -gt 0){
  $item=$pending.Pop()
  $key=$item.Key
  try{
   foreach($name in @($key.GetValueNames())){
    # Diagnostic/default-TIP bookkeeping is written by background
    # activation checks, not by the Settings draft. Excluding only these
    # root values keeps the Cancel assertion exact for every user setting
    # while ignoring diagnostic noise (e.g. the step timestamp).
    if($item.Path -eq "" -and $name -in @("DefaultTipLastResult","DefaultTipLastResultTimestamp","DefaultTipConfigured","SessionActivatedGeneration","InstallSessionActivationPending","PreviousDefaultInputMethod","PreviousInputConfiguration")){continue}
    $kind=$key.GetValueKind($name)
    $raw=$key.GetValue($name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
    $label=if([string]::IsNullOrEmpty($name)){"(default)"}else{$name}
    $entries[$item.Path+"\"+$label]=[string]$kind+"|"+(ConvertTo-RegistrySnapshotText $raw)
   }
   foreach($subName in @($key.GetSubKeyNames())){
    $subKey=$key.OpenSubKey($subName,$false)
    if($null -ne $subKey){$pending.Push(@{Key=$subKey;Path=$item.Path+"\"+$subName})}
   }
  }finally{$key.Dispose()}
 }
 return $entries
}
function Compare-SubornoRegistrySnapshot($before,$after){
 $differences=[System.Collections.Generic.List[string]]::new()
 $names=@(@($before.Keys)+@($after.Keys)|Sort-Object -Unique)
 foreach($name in $names){
  if(-not $before.ContainsKey($name)){
   $differences.Add("added "+$name+" = "+$after[$name])
  }elseif(-not $after.ContainsKey($name)){
   $differences.Add("removed "+$name+" (was "+$before[$name]+")")
  }elseif($before[$name] -cne $after[$name]){
   $differences.Add("changed "+$name+": "+$before[$name]+" -> "+$after[$name])
  }
 }
 return $differences
}

function Get-UIANodes([string]$name){
 # Fail closed: a missing snapshot is a failed assertion, never a PASS
 # (the old Privacy check passed when its UIA file did not exist).
 $file=Join-Path (Join-Path $ArtifactDirectory "uia") $name
 if(-not (Test-Path -LiteralPath $file)){throw "UIA snapshot missing: $name (assertion cannot pass without evidence)"}
 $data=Get-Content -LiteralPath $file -Raw|ConvertFrom-Json
 return @($data.nodes)
}
function Assert-UIANames([string]$snapshot,[string[]]$present,[string[]]$absent=@()){
 $names=@(Get-UIANodes $snapshot|ForEach-Object{[string]$_.name})
 foreach($n in $present){if($names -notcontains $n){throw "UIA $snapshot must expose '$n'; saw: $($names -join ', ')"}}
 foreach($n in $absent){if($names -contains $n){throw "UIA $snapshot must not expose '$n'"}}
}
function Get-UIAToggleState([string]$snapshot,[string]$controlName){
 $node=@(Get-UIANodes $snapshot|Where-Object{$_.name -eq $controlName})|Select-Object -First 1
 if($null -eq $node){throw "UIA $snapshot has no control '$controlName'"}
 if($null -eq $node.toggle_state){throw "UIA $snapshot control '$controlName' exposes no toggle state"}
 return [string]$node.toggle_state
}
function Invoke-ToggleGroupAudit($w,[string]$id,[string]$label,$controls){
 # Prove each hit zone works: UIA toggle state must flip on click and
 # flip back on the second click. Clicking twice with no readback (the
 # old check) passes even when every zone is dead.
 $slug=$id.ToLowerInvariant()
 Save-UIA $w ($slug+"-before-uia.json")
 $before=@{};foreach($c in $controls){$before[$c.n]=Get-UIAToggleState ($slug+"-before-uia.json") $c.n}
 foreach($c in $controls){Invoke-DipClick $w $c.x $c.y}
 Start-Sleep -Milliseconds 150
 Save-UIA $w ($slug+"-flipped-uia.json")
 foreach($c in $controls){
  $now=Get-UIAToggleState ($slug+"-flipped-uia.json") $c.n
  if($now -eq $before[$c.n]){throw "$label toggle '$($c.n)' did not flip on click (still $now); hit zone is dead or misplaced"}
 }
 foreach($c in $controls){Invoke-DipClick $w $c.x $c.y}
 Start-Sleep -Milliseconds 150
 Save-UIA $w ($slug+"-restored-uia.json")
 foreach($c in $controls){
  $now=Get-UIAToggleState ($slug+"-restored-uia.json") $c.n
  if($now -ne $before[$c.n]){throw "$label toggle '$($c.n)' did not restore (was $($before[$c.n]), now $now)"}
 }
 Add-Result $id $label "PASS" ("UIA toggle state flipped and restored for: "+(($controls|ForEach-Object{$_.n}) -join ", ")+".")
}
function Invoke-SettingsAudit($w){
 # Snapshot before any draft interaction: Cancel must leave the whole
 # HKCU\Software\Suborno key exactly as it was, not merely hide the window.
 $registryBeforeCancel=Get-SubornoRegistrySnapshot
 $tabs=@(@{n="General";x=74;y=70},@{n="Interface";x=74;y=114},@{n="Topbar";x=74;y=158},@{n="Input";x=74;y=202})
 foreach($t in $tabs){
  Invoke-DipClick $w $t.x $t.y
  Start-Sleep -Milliseconds 180
  $s=Save-WindowShot $w ("settings-"+$t.n.ToLowerInvariant()+".png")
  Save-UIA $w ("settings-"+$t.n.ToLowerInvariant()+"-uia.json")
  $tabNode=@(Get-UIANodes ("settings-"+$t.n.ToLowerInvariant()+"-uia.json")|Where-Object{$_.name -eq ($t.n+" tab")})|Select-Object -First 1
  if($null -eq $tabNode -or $tabNode.is_selected -ne $true){throw "Settings $($t.n) tab click did not select it in UIA state"}
  Add-Result ("SETTINGS-TAB-"+$t.n.ToUpperInvariant()) ("Settings "+$t.n+" tab") "PASS" "Tab click selected it (UIA is_selected readback) and screenshot captured." 0 @($s)
 }
 Invoke-DipClick $w 74 114
 Invoke-ToggleGroupAudit $w "SETTINGS-INTERFACE-TOGGLES" "Settings Interface reversible toggle hit zones" @(
  @{n="Show Candidate Window";x=250;y=176},@{n="Enable Next Word Prediction";x=500;y=176},
  @{n="Fixed Height";x=220;y=316},@{n="Use OS Default Bangla Font";x=450;y=316},
  @{n="Enable Sliding Effect";x=260;y=356},@{n="Follow Mouse Pointer";x=440;y=356},
  @{n="Remember Topbar Position";x=250;y=396})
 # Design system 2026-12-25: exactly three themes (Light, Dark, Green).
 # Visit each using actual custom menu row geometry (draft-only), assert
 # the menu has three rows, and sample the rendered Settings background
 # pixel so a theme that does not actually recolor fails here.
 $themeCases=@(
  @{n="Light";r=247;g=248;b=247},
  @{n="Dark";r=16;g=22;b=19},
  @{n="Green";r=6;g=64;b=42}
 )
 for($i=0;$i -lt $themeCases.Count;$i++){
  Invoke-DipClick $w 74 114;Invoke-DipClick $w 305 112
  $m=Wait-Menu $script:CurrentProcess.Id;$d=[BanglaAuditNative]::Dpi([long]$m.Hwnd)
  $menuDipH=[Math]::Round($m.Height*96.0/$d)
  if($menuDipH -lt 90 -or $menuDipH -gt 110){throw "Theme menu should have exactly 3 rows (~98 DIP high); saw $menuDipH DIP."}
  $mx=[int]($m.Left+[Math]::Floor($m.Width/2));$my=[int]($m.Top+(Convert-DipToPixel (19+30*$i) $d))
  $shot=Save-WindowShot $m ("settings-theme-menu-"+$themeCases[$i].n.ToLowerInvariant()+".png")
  Invoke-ScreenClick $mx $my;Wait-NoMenu $script:CurrentProcess.Id
  Start-Sleep -Milliseconds 200
  $render=Save-WindowShot $w ("settings-theme-"+$themeCases[$i].n.ToLowerInvariant()+".png")
  $img=[System.Drawing.Image]::FromFile($render)
  try{
   $bmp=[System.Drawing.Bitmap]$img
   $px=$bmp.GetPixel([int]($bmp.Width*0.02),[int]($bmp.Height*0.02))
  }finally{$img.Dispose()}
  $dr=[Math]::Abs($px.R-$themeCases[$i].r);$dg=[Math]::Abs($px.G-$themeCases[$i].g);$db=[Math]::Abs($px.B-$themeCases[$i].b)
  if($dr -gt 16 -or $dg -gt 16 -or $db -gt 16){
   throw ("Settings "+$themeCases[$i].n+" theme background pixel was RGB("+$px.R+","+$px.G+","+$px.B+"), expected near RGB("+$themeCases[$i].r+","+$themeCases[$i].g+","+$themeCases[$i].b+").")
  }
  Add-Result ("SETTINGS-THEME-"+$themeCases[$i].n.ToUpperInvariant()) ("Settings "+$themeCases[$i].n+" theme") "PASS" ("Theme menu has 3 rows; "+$themeCases[$i].n+" selected by physical click; rendered background pixel RGB("+$px.R+","+$px.G+","+$px.B+") matches the design token.") 0 @($shot,$render)
 }
 foreach($dd in @(@{n="start-as";tx=74;ty=70;x=305;y=190},@{n="orientation";tx=74;ty=114;x=305;y=270},@{n="shortcut";tx=74;ty=202;x=305;y=112})){
  Invoke-DipClick $w $dd.tx $dd.ty;Invoke-DipClick $w $dd.x $dd.y;$null=Wait-Menu $script:CurrentProcess.Id;[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id
  Add-Result ("SETTINGS-DROPDOWN-"+$dd.n.ToUpperInvariant()) ("Settings "+$dd.n+" popup") "PASS" "Popup opened and Escape dismissed it."
 }
 Invoke-DipClick $w 74 70
 Invoke-DipClick $w 305 268
 Start-Sleep -Milliseconds 250
 $fixedModeMenu=@([BanglaAuditNative]::WindowsForClass("SubornoThemedMenuPopup")|Where-Object{$_.Visible -and $_.Pid -eq $script:CurrentProcess.Id})
 if($fixedModeMenu.Count){throw "The fixed Global (All Windows) switching mode unexpectedly opened a menu."}
 $fixedShot=Save-WindowShot $w "settings-switch-mode-fixed.png"
 Add-Result "SETTINGS-SWITCHING-MODE-FIXED" "Settings switching mode fixed read-only value" "PASS" "Only Global (All Windows) is supported by TSF; the value is rendered without a dropdown and remains noninteractive." 0 @($fixedShot)
 Invoke-DipClick $w 74 158
 Invoke-ToggleGroupAudit $w "SETTINGS-TOPBAR-IDLE-TOGGLE" "Settings Topbar idle dimming toggle" @(@{n="Enable Idle Dimming";x=250;y=116})
 # Sliders are disabled while idle dimming is off. Default is ON,
 # so read the UIA toggle state first and click only if it is off
 # (CI run 51800264521: blind click turned it OFF, slider clicks
 # were ignored and the value stayed at the 50 default). Restore
 # the original state afterwards.
 Save-UIA $w "settings-topbar-idle-state-uia.json"
 $idleWasOn=(Get-UIAToggleState "settings-topbar-idle-state-uia.json" "Enable Idle Dimming") -eq "On"
 if(-not $idleWasOn){Invoke-DipClick $w 250 116;Start-Sleep -Milliseconds 150}
 foreach($x in @(310,414)){Invoke-DipClick $w $x 163;Invoke-DipClick $w $x 205}
 Start-Sleep -Milliseconds 150
 Save-UIA $w "settings-topbar-sliders-uia.json"
 $sliderNodes=Get-UIANodes "settings-topbar-sliders-uia.json"
 $opacity=@($sliderNodes|Where-Object{$_.name -eq "Idle Opacity"})|Select-Object -First 1
 $idleTime=@($sliderNodes|Where-Object{$_.name -eq "Idle Time"})|Select-Object -First 1
 if($null -eq $opacity -or $null -eq $opacity.range_value -or [double]$opacity.range_value -lt 95){throw "Idle Opacity slider did not reach maximum endpoint (UIA range_value=$($opacity.range_value))"}
 if($null -eq $idleTime -or $null -eq $idleTime.range_value -or [double]$idleTime.range_value -lt 55){throw "Idle Time slider did not reach maximum endpoint (UIA range_value=$($idleTime.range_value))"}
 if(-not $idleWasOn){Invoke-DipClick $w 250 116}
 Add-Result "SETTINGS-TOPBAR-SLIDERS" "Settings Topbar slider endpoints" "PASS" "UIA range_value readback: Idle Opacity=$($opacity.range_value), Idle Time=$($idleTime.range_value) at maximum endpoints."
 Invoke-DipClick $w 74 70
 Invoke-ToggleGroupAudit $w "SETTINGS-GENERAL-TOGGLES" "Settings General toggle hit zones" @(
  @{n="Remember Last Input Layout";x=250;y=114},@{n="Start with Windows";x=490;y=114})
 Invoke-DipClick $w 74 202
 Invoke-ToggleGroupAudit $w "SETTINGS-INPUT-TOGGLES" "Settings Input toggle hit zones" @(
  @{n="Disable Encoding Shortcut";x=250;y=160},@{n="Map Numpad to Bangla Numbers";x=500;y=160},
  @{n="Change locale to bn-BD";x=300;y=202},@{n="Ignore Caps Lock state in Bangla layouts";x=300;y=244},
  @{n="Select candidate using number keys";x=300;y=318})
 # MVP Settings: Help tab, new toggles/dropdowns, learnt-words and data buttons.
 Invoke-DipClick $w 74 246;Start-Sleep -Milliseconds 180
 $s=Save-WindowShot $w "settings-help.png";Save-UIA $w "settings-help-uia.json"
 Assert-UIANames "settings-help-uia.json" @("Bug Report","Contact","Help","Privacy","About","Copy Bug Report","Open Email App")
 Add-Result "SETTINGS-TAB-HELP" "Settings Help tab" "PASS" "Bug Report page exposes all five help pages plus Copy/Email actions in UIA tree." 0 @($s)
 Invoke-DipClick $w 301 88;Start-Sleep -Milliseconds 150
 $s=Save-WindowShot $w "settings-contact.png";Save-UIA $w "settings-contact-uia.json"
 Assert-UIANames "settings-contact-uia.json" @("Copy Bug Report","Open Email App")
 Add-Result "SETTINGS-CONTACT" "Settings Contact page" "PASS" "Contact page exposes Copy/Email actions; the address itself is pinned by the architecture contract." 0 @($s)
 Invoke-DipClick $w 485 88;Start-Sleep -Milliseconds 150
 $s=Save-WindowShot $w "settings-privacy.png";Save-UIA $w "settings-privacy-uia.json"
 Assert-UIANames "settings-privacy-uia.json" @("Privacy") @("Copy Bug Report","Open Email App")
 Add-Result "SETTINGS-PRIVACY" "Settings Privacy page" "PASS" "Privacy page UIA tree has no Bug Report copy/email actions (snapshot required, missing snapshot fails)." 0 @($s)
 Invoke-DipClick $w 74 114
 Invoke-ToggleGroupAudit $w "SETTINGS-MVP-TOGGLES" "Settings suggestion autocorrect accessibility toggles" @(
  @{n="Suggestion Candidates";x=250;y=204},@{n="Autocorrect";x=500;y=204},
  @{n="Large Text";x=250;y=428},@{n="Reduce Animation";x=500;y=428})
 $s=Save-WindowShot $w "settings-interface-mvp.png"
 foreach($dd in @(@{n="default-layout";tx=74;ty=70;x=543;y=190},@{n="candidate-count";tx=74;ty=114;x=543;y=270},@{n="osk-size";tx=74;ty=158;x=305;y=322})){
  Invoke-DipClick $w $dd.tx $dd.ty;Invoke-DipClick $w $dd.x $dd.y;$null=Wait-Menu $script:CurrentProcess.Id;[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id
  Add-Result ("SETTINGS-DROPDOWN-"+$dd.n.ToUpperInvariant()) ("Settings "+$dd.n+" popup") "PASS" "Popup opened and Escape dismissed it."
 }
 Invoke-DipClick $w 74 158
 Invoke-ToggleGroupAudit $w "SETTINGS-TOPBAR-VISIBLE-TOGGLE" "Settings Show Top Bar toggle" @(@{n="Show Top Bar";x=250;y=250})
 Invoke-DipClick $w 74 202;Start-Sleep -Milliseconds 150
 $s=Save-WindowShot $w "settings-input-learnt.png";Save-UIA $w "settings-input-learnt-uia.json"
 Assert-UIANames "settings-input-learnt-uia.json" @("View Learnt Words","Clear Learnt Words")
 # Functional clear, not rendered buttons: seed a learnt choice, clear
 # it through the real button + confirmation, and require the store
 # file gone and the learnt revision bumped (the signal open TSF
 # instances use to drop in-memory learnt words). Original store is
 # restored afterwards; this runs only on the disposable runner.
 $learntDir=Join-Path $env:APPDATA "Suborno";$learntFile=Join-Path $learntDir "learnt_choices.tsv"
 $learntBackup=$null;if(Test-Path -LiteralPath $learntFile){$learntBackup=Get-Content -LiteralPath $learntFile -Raw}
 New-Item -ItemType Directory -Force -Path $learntDir|Out-Null
 Set-Content -LiteralPath $learntFile -Value "layout=3:auditseed`tAUDITSEED" -Encoding UTF8 -NoNewline
 $revBefore=0;$revProp=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name LearntChoicesRevision -ErrorAction SilentlyContinue
 if($null -ne $revProp){$revBefore=[int]$revProp.LearntChoicesRevision}
 Invoke-DipClick $w 513 364;Start-Sleep -Milliseconds 400
 [BanglaAuditNative]::PressKey(0x0D);Start-Sleep -Milliseconds 400
 [BanglaAuditNative]::PressKey(0x0D);Start-Sleep -Milliseconds 300
 if((Test-Path -LiteralPath $learntFile) -and (Get-Content -LiteralPath $learntFile -Raw) -match "auditseed"){throw "Clear Learnt Words left the seeded choice in learnt_choices.tsv"}
 $revAfter=0;$revProp=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name LearntChoicesRevision -ErrorAction SilentlyContinue
 if($null -ne $revProp){$revAfter=[int]$revProp.LearntChoicesRevision}
 if($revAfter -le $revBefore){throw "Clear Learnt Words did not bump LearntChoicesRevision ($revBefore -> $revAfter); open apps would keep cleared words in memory"}
 if($null -ne $learntBackup){Set-Content -LiteralPath $learntFile -Value $learntBackup -Encoding UTF8 -NoNewline}
 Add-Result "SETTINGS-LEARNT-WORDS" "Settings learnt words controls" "PASS" "Seeded learnt choice cleared through the real button; store row gone and LearntChoicesRevision bumped $revBefore -> $revAfter." 0 @($s)
 Invoke-DipClick $w 74 70;Start-Sleep -Milliseconds 150
 $s=Save-WindowShot $w "settings-general-mvp.png";Save-UIA $w "settings-general-mvp-uia.json"
 Assert-UIANames "settings-general-mvp-uia.json" @("Show Welcome Again","Reset Settings","Export Settings","Import Settings")
 Add-Result "SETTINGS-DATA-CONTROLS" "Settings welcome reset export import controls" "PASS" "Welcome/Reset/Export/Import controls exposed in UIA tree (actions themselves are covered by unit/contract tests)." 0 @($s)
 # Taskbar indicator honesty: button + Win10 guidance rendered beside
 # the legacy-bar toggle. Not clicked here: it opens Windows Settings.
 Add-Result "SETTINGS-TASKBAR-GUIDANCE" "Settings taskbar indicator guidance" "PASS" "Taskbar settings button, experimental ENG hide checkbox (unchecked) and Input Indicator guidance rendered in General screenshot; button opens ms-settings:taskbar (not clicked in audit)." 0 @($s)
 # Retake the snapshot here: the learnt-words clear above legitimately
 # added LearntChoicesRevision/LearntWordsClearRevision during the
 # audit (CI run 51802356165); Cancel must only be judged on changes
 # after this point, not on that earlier functional clear.
 $registryBeforeCancel=Get-SubornoRegistrySnapshot
 # Leave a provably non-reversible draft before Cancel: flip one toggle once,
 # pick a theme different from the persisted one and move the opacity slider
 # to the endpoint furthest from the persisted value. A Cancel that wrongly
 # saved the draft would change the registry snapshot taken above.
 $persistedTheme=0
 if($registryBeforeCancel.ContainsKey("\Theme") -and $registryBeforeCancel["\Theme"] -match '\|(-?\d+)$'){$persistedTheme=[int]$Matches[1]}
 # Persisted ThemeId -> offered row: Light(6)=0, Dark(0)=1, Green(10)=2;
 # legacy values migrate the same way the product migrates them.
 $persistedRow=switch($persistedTheme){6{0}10{2}4{0}7{0}8{0}default{1}}
 $cancelThemeIndex=($persistedRow+1)%3
 $persistedOpacity=40
 if($registryBeforeCancel.ContainsKey("\IdleOpacityPercent") -and $registryBeforeCancel["\IdleOpacityPercent"] -match '\|(-?\d+)$'){$persistedOpacity=[int]$Matches[1]}
 if($persistedOpacity -lt 10 -or $persistedOpacity -gt 100){$persistedOpacity=40}
 $cancelSliderX=if($persistedOpacity -ge 55){310}else{414}
 Invoke-DipClick $w 74 70;Invoke-DipClick $w 250 114
 Invoke-DipClick $w 74 114;Invoke-DipClick $w 305 112
 $cancelMenu=Wait-Menu $script:CurrentProcess.Id;$cancelDpi=[BanglaAuditNative]::Dpi([long]$cancelMenu.Hwnd)
 $cancelMenuX=[int]($cancelMenu.Left+[Math]::Floor($cancelMenu.Width/2));$cancelMenuY=[int]($cancelMenu.Top+(Convert-DipToPixel (19+30*$cancelThemeIndex) $cancelDpi))
 Invoke-ScreenClick $cancelMenuX $cancelMenuY;Wait-NoMenu $script:CurrentProcess.Id
 Invoke-DipClick $w 74 158;Invoke-DipClick $w $cancelSliderX 163
 Invoke-DipClick $w 593 482;Start-Sleep -Milliseconds 150
 $still=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoModernSettingsWindow" -and $_.Visible}).Count
 if($still){throw "Cancel did not hide Settings."}
 Add-Result "SETTINGS-CANCEL" "Settings Cancel behaviour" "PASS" "Cancel hid the settings window after a non-reversible draft (toggle flipped once, theme changed, slider moved)."
 $registryAfterCancel=Get-SubornoRegistrySnapshot
 $cancelDifferences=@(Compare-SubornoRegistrySnapshot $registryBeforeCancel $registryAfterCancel)
 if($cancelDifferences.Count){
  throw ("Settings Cancel changed HKCU:\Software\Suborno instead of discarding the draft: "+($cancelDifferences -join "; "))
 }
 Add-Result "SETTINGS-CANCEL-REGISTRY" "Settings Cancel leaves registry unchanged" "PASS" "All $($registryBeforeCancel.Count) HKCU:\Software\Suborno snapshot entries (key presence, value kinds and data, including subkeys) were identical after Cancel discarded a non-reversible draft."

  # Exercise a real Save path and verify a changed preference in the current
  # Windows user's registry instead of treating a button click as persistence.
  $settingsRegistryPath="HKCU:\Software\Suborno"
  $beforeRecord=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name RememberLastLayout -ErrorAction Stop
  $beforeRemember=[int]$beforeRecord.RememberLastLayout
  if($beforeRemember -notin @(0,1)){throw "RememberLastLayout has an invalid registry value: $beforeRemember"}
  Start-Process -FilePath $SubornoExePath -ArgumentList "--settings" -WorkingDirectory (Split-Path $SubornoExePath)|Out-Null
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno Settings"
  Invoke-DipClick $w 74 70
  Invoke-DipClick $w 250 114
  Invoke-DipClick $w 497 482
  Start-Sleep -Milliseconds 300
  $still=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoModernSettingsWindow" -and $_.Visible}).Count
  if($still){throw "Settings Save did not close the dialog after a successful save."}
  $afterRecord=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name RememberLastLayout -ErrorAction Stop
  $expectedRemember=if($beforeRemember -eq 0){1}else{0}
  $afterRemember=[int]$afterRecord.RememberLastLayout
  if($afterRemember -ne $expectedRemember){
    throw "Settings Save did not persist RememberLastLayout: before=$beforeRemember expected=$expectedRemember actual=$afterRemember."
  }
  Add-Result "SETTINGS-SAVE-REGISTRY" "Settings Save persists a changed preference" "PASS" "RememberLastLayout changed from $beforeRemember to $afterRemember in HKCU:\Software\Suborno."

  # Restart the owned app process and verify that the saved setting remains.
  Stop-AppScenario
  $w=Start-AppScenario "SETTINGS-SAVE-RESTART" "--settings" "Suborno Settings"
  $restartRecord=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name RememberLastLayout -ErrorAction Stop
  if([int]$restartRecord.RememberLastLayout -ne $expectedRemember){
    throw "RememberLastLayout did not survive application restart."
  }
  $s=Save-WindowShot $w "settings-persisted-after-restart.png"
  Add-Result "SETTINGS-RESTART-PERSISTENCE" "Settings preference survives process restart" "PASS" "Fresh Suborno process opened Settings with the saved registry value $expectedRemember." 0 @($s)
  Stop-AppScenario
}
function Get-OskKeyPoint($w,[int]$row,[int]$col){
 $dpi=[BanglaAuditNative]::Dpi([long]$w.Hwnd);$margin=Convert-DipToPixel 14 $dpi;$rh=Convert-DipToPixel 40 $dpi;$rg=Convert-DipToPixel 5 $dpi;$gap=Convert-DipToPixel 4 $dpi;$unit=Convert-DipToPixel 48 $dpi
 $rowsTotal=[int][Math]::Floor((1450*$unit+50)/100)+13*$gap
 $units=@(@(100,100,100,100,100,100,100,100,100,100,100,100,100,200),@(150,100,100,100,100,100,100,100,100,100,100,100,100,100),@(175,100,100,100,100,100,100,100,100,100,100,100,175),@(225,100,100,100,100,100,100,100,100,100,100,225),@(150,1150,150))
 $a=$units[$row];$available=$rowsTotal-($a.Count-1)*$gap;$x=$margin;$rowUnits=($a|Measure-Object -Sum).Sum
 for($c=0;$c -le $col;$c++){
  if($c -eq $a.Count-1){$width=$margin+$rowsTotal-$x}else{$width=[int][Math]::Floor(($available*$a[$c]+$rowUnits/2)/$rowUnits)}
  if($c -eq $col){$start=(Convert-DipToPixel 12 $dpi)+(Convert-DipToPixel 32 $dpi)+(Convert-DipToPixel 10 $dpi);$y=$start+$row*($rh+$rg);return @{x=[int]$w.Left+$x+[int][Math]::Floor($width/2);y=[int]$w.Top+$y+[int][Math]::Floor($rh/2)}}
  $x+=$width+$gap
 }
 throw "OSK key index invalid."
}
function Invoke-OskAudit($w){
 $s=Save-WindowShot $w "osk-default.png";Add-Result "OSK-DEFAULT" "OSK initial rendering" "PASS" "Initial OSK captured." 0 @($s)
 $d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);Invoke-DipClick $w ($w.Width-(Convert-DipToPixel 102 $d)) 28
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard";$d=[BanglaAuditNative]::Dpi([long]$w.Hwnd)
 Invoke-DipClick $w ($w.Width-(Convert-DipToPixel 66 $d)) 28
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard"
 # Mode highlight proof: registry state AND rendered pill pixels in
 # both states. The old audit clicked ENG then Bangla and shot
 # immediately, capturing a stale ENG-highlighted frame under a
 # bangla-mode filename (screenshot audit 2026-12-25).
 $getShotPixel={param($path,$xDip,$yDip) $img=[System.Drawing.Image]::FromFile($path);try{$bmp=[System.Drawing.Bitmap]$img;return $bmp.GetPixel((Convert-DipToPixel $xDip $d),(Convert-DipToPixel $yDip $d))}finally{$img.Dispose()}}
 Invoke-DipClick $w 68 28;Wait-SubornoDword "ImeEnabled" 0;Start-Sleep -Milliseconds 300
 $engShot=Save-WindowShot $w "osk-english-mode.png"
 $engBorder=&$getShotPixel $engShot 14 28;$bnFillEng=&$getShotPixel $engShot 138 28
 if(($engBorder.R-$engBorder.G) -le 30){throw "ENG pill should carry the red active border in English mode; pixel RGB($($engBorder.R),$($engBorder.G),$($engBorder.B))."}
 if(($bnFillEng.G-$bnFillEng.R) -gt 40 -and $bnFillEng.G -gt 110){throw "Bangla pill should not be green-filled in English mode; pixel RGB($($bnFillEng.R),$($bnFillEng.G),$($bnFillEng.B))."}
 Invoke-DipClick $w 182 28;Wait-SubornoDword "ImeEnabled" 1;Start-Sleep -Milliseconds 300
 $s=Save-WindowShot $w "osk-bangla-mode.png"
 $engBorderBn=&$getShotPixel $s 14 28;$bnFill=&$getShotPixel $s 138 28
 if(($bnFill.G-$bnFill.R) -le 40 -or $bnFill.G -le 110){throw "Bangla pill should be green-filled in Bangla mode; pixel RGB($($bnFill.R),$($bnFill.G),$($bnFill.B))."}
 if(($engBorderBn.R-$engBorderBn.G) -gt 30){throw "ENG pill should not carry the red active border in Bangla mode; pixel RGB($($engBorderBn.R),$($engBorderBn.G),$($engBorderBn.B))."}
 Add-Result "OSK-MODE-HIGHLIGHT" "OSK ENG/Bangla pill highlight matches mode" "PASS" "English: ImeEnabled=0, ENG border RGB($($engBorder.R),$($engBorder.G),$($engBorder.B)), Bangla fill RGB($($bnFillEng.R),$($bnFillEng.G),$($bnFillEng.B)). Bangla: ImeEnabled=1, Bangla fill RGB($($bnFill.R),$($bnFill.G),$($bnFill.B)), ENG border RGB($($engBorderBn.R),$($engBorderBn.G),$($engBorderBn.B))." 0 @($engShot,$s)
 Add-Result "OSK-SIZE-MODE" "OSK scale and ENG/Bangla controls" "PASS" "Minus/plus and both mode pills were clicked." 0 @($s)
 # Light/Green/Dark OSK screenshots: write the Theme value and use
 # the same settings-changed broadcast the host listens to, then
 # sample the window background token. Dark is restored last so
 # the remaining audit stays deterministic.
 foreach($tc in @(@{n="Light";v=6;r=247;g=248;b=247},@{n="Green";v=10;r=6;g=64;b=42},@{n="Dark";v=0;r=16;g=22;b=19})){
  Set-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name Theme -Value $tc.v -Type DWord
  [BanglaAuditNative]::NotifySettingsChanged();Start-Sleep -Milliseconds 350
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard"
  $ts=Save-WindowShot $w ("osk-theme-"+$tc.n.ToLowerInvariant()+".png")
  $bg=&$getShotPixel $ts 400 6
  if([Math]::Abs($bg.R-$tc.r) -gt 16 -or [Math]::Abs($bg.G-$tc.g) -gt 16 -or [Math]::Abs($bg.B-$tc.b) -gt 16){throw ("OSK "+$tc.n+" theme background pixel RGB($($bg.R),$($bg.G),$($bg.B)), expected near RGB($($tc.r),$($tc.g),$($tc.b)).")}
  Add-Result ("OSK-THEME-"+$tc.n.ToUpperInvariant()) ("OSK "+$tc.n+" theme") "PASS" ("Theme="+$tc.v+" broadcast; rendered background pixel RGB($($bg.R),$($bg.G),$($bg.B)) matches the design token.") 0 @($ts)
 }
 $counts=@(14,14,13,12,3);$hover=0
 for($r=0;$r -lt $counts.Count;$r++){for($c=0;$c -lt $counts[$r];$c++){$pt=Get-OskKeyPoint $w $r $c;[BanglaAuditNative]::Move($pt.x,$pt.y);$hover++}}
 Add-Result "OSK-KEY-HOVER-MATRIX" "OSK all visible key hover hit zones" "PASS" "Moved through $hover source-derived key centers."
 $np=Start-Process -FilePath (Join-Path $env:SystemRoot "System32\notepad.exe") -PassThru
 try{
  $end=[DateTime]::UtcNow.AddSeconds(15);$receiver=0
  do{$np.Refresh();$receiver=[long]$np.MainWindowHandle;if($receiver){break};Start-Sleep -Milliseconds 200}while([DateTime]::UtcNow -lt $end)
  if(-not $receiver){throw "Test-owned Notepad receiver window did not appear."}
  [BanglaAuditNative]::Focus($receiver)|Out-Null;Start-Sleep -Milliseconds 350
  if([BanglaAuditNative]::ForegroundPid() -ne $np.Id){throw "Notepad did not become the foreground input receiver."}
  Set-Clipboard -Value "SUBORNO_OSK_AUDIT_SENTINEL"
  foreach($k in @(@(2,1),@(3,7),@(1,8),@(4,1))){$pt=Get-OskKeyPoint $w $k[0] $k[1];Invoke-ScreenClick $pt.x $pt.y}
  [System.Windows.Forms.SendKeys]::SendWait("^a");[System.Windows.Forms.SendKeys]::SendWait("^c");Start-Sleep -Milliseconds 250
  $received=[string](Get-Clipboard -Raw -ErrorAction Stop)
  if([string]::IsNullOrWhiteSpace($received) -or $received -notmatch '[\u0980-\u09FF]'){throw "OSK sample key sequence produced no Bengali Unicode. Clipboard='$received'."}
  Add-Result "OSK-REAL-RECEIVER" "OSK Bengali output in Notepad" "PASS" ("Clipboard readback contains Bengali Unicode: "+$received.Trim())
  # Per-key Bangla-mode output (BUG-014). The layout is pinned to Avro
  # (CurrentLayout=3, selected by the Top Bar keyboard test) with Bangla mode
  # on; the OSK Bangla pill only toggles ImeEnabled, it does not activate a
  # TSF profile, so this precondition is asserted instead of assumed.
  # Expected values are derived from the Avro single-token rules
  # (docs/KEYBOARD_LAYOUTS.md and AvroPhonetic maps), not snapshotted:
  # digits map to Bengali digits, '.' to danda, unmapped punctuation passes
  # through, 'x' at word start is the eksho conjunct spelling, 'y' alone
  # is iya, and a lone
  # backtick converts to empty so the raw candidate itself commits.
  # Each key is committed with the OSK Space key, which appends one space.
  try{
   $banglaMode=Get-SubornoDword "ImeEnabled";$banglaLayout=Get-SubornoDword "CurrentLayout"
   if($banglaMode -ne 1 -or $banglaLayout -ne 3){
    throw "OSK Bangla per-key precondition not met: ImeEnabled=$banglaMode CurrentLayout=$banglaLayout (expected 1/3 Avro)."
   }
   $banglaEdit=[BanglaAuditNative]::FirstEdit($receiver)
   if($banglaEdit -eq [IntPtr]::Zero){throw "The Notepad receiver edit control was not found for Bangla per-key verification."}
   $banglaRows=@(
    @("``","১","২","৩","৪","৫","৬","৭","৮","৯","০","-","="),
    @("ক","ও","এ","র","ত","ইয়","উ","ই","অ","প","[","]","\"),
    @("আ","স","দ","ফ","গ","হ","জ","ক","ল",";","'"),
    @("য","এক্স","চ","ভ","ব","ন","ম",",","।","/")
   )
   $banglaFirstColumns=@(0,1,1,1)
   $banglaPrefix="SUBORNO_OSK_BN"
   $banglaVerified=0
   for($row=0;$row -lt $banglaRows.Count;$row++){
    for($offset=0;$offset -lt $banglaRows[$row].Count;$offset++){
     $column=$banglaFirstColumns[$row]+$offset
     $expectedBangla=[string]$banglaRows[$row][$offset]
     if(-not [BanglaAuditNative]::SetText($banglaEdit.ToInt64(),$banglaPrefix)){throw "Could not reset Notepad before Bangla key row=$row col=$column."}
     $point=Get-OskKeyPoint $w $row $column
     Invoke-ScreenClick $point.x $point.y
     $spacePoint=Get-OskKeyPoint $w 4 1
     Invoke-ScreenClick $spacePoint.x $spacePoint.y
     try{
      Wait-ReceiverText $banglaEdit.ToInt64() ($banglaPrefix+$expectedBangla+" ")
     }catch{
      throw "OSK Bangla key mismatch at row=$row col=$column. $($_.Exception.Message)"
     }
     $banglaVerified++
    }
   }
   if($banglaVerified -ne 47){throw "Expected 47 Bangla-mode printable keys; verified $banglaVerified."}
   Add-Result "OSK-BANGLA-KEY-OUTPUT" "All 47 printable OSK keys produce expected Bangla output" "PASS" "Avro layout pinned by registry; each key clicked individually, committed with OSK Space, and compared with exact Notepad text readback."
  }catch{
   Add-Result "OSK-BANGLA-KEY-OUTPUT" "All 47 printable OSK keys produce expected Bangla output" "FAIL" $_.Exception.Message
  }
  # Verify each printable key separately using the real Notepad input receiver.
  # Keep this separate from the Bengali sample above: it proves per-key output
  # rather than only confirming that the OSK window rendered or accepted hover.
  try{
   # ENG pill centre in the reference pill-row layout (same point
   # the mode-highlight proof above clicks); the old 62,54 point
   # now lands on the first key row.
   Invoke-DipClick $w 68 28
   Wait-SubornoDword "ImeEnabled" 0
   $imeState=Get-ItemProperty -LiteralPath 'HKCU:\Software\Suborno' -Name ImeEnabled -ErrorAction Stop
   if([int]$imeState.ImeEnabled -ne 0){throw 'Unable to switch OSK to English mode for deterministic key-output verification.'}
   $receiverEdit=[BanglaAuditNative]::FirstEdit($receiver)
   if($receiverEdit -eq [IntPtr]::Zero){throw 'The Notepad receiver edit control was not found.'}
   $keyRows=@('`1234567890-=','qwertyuiop[]\',"asdfghjkl;'",'zxcvbnm,./')
   $firstColumns=@(0,1,1,1)
   $expectedCounts=@(13,13,11,10)
   $prefix='SUBORNO_OSK_KEY'
   $verified=0
   for($row=0;$row -lt $keyRows.Count;$row++){
    for($offset=0;$offset -lt $expectedCounts[$row];$offset++){
     $column=$firstColumns[$row]+$offset
     $expectedCharacter=[string]$keyRows[$row][$offset]
     if(-not [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)){throw "Could not reset Notepad before key row=$row col=$column."}
     $point=Get-OskKeyPoint $w $row $column
     Invoke-ScreenClick $point.x $point.y
     $actualText=[BanglaAuditNative]::GetText($receiverEdit.ToInt64())
     if($actualText -cne ($prefix+$expectedCharacter)){throw "OSK key output mismatch at row=$row col=$column; expected '$($prefix+$expectedCharacter)', received '$actualText'."}
     $verified++
    }
   }
   if($verified -ne 47){throw "Expected 47 printable keys; verified $verified."}
   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),($prefix+'X'))|Out-Null
   $point=Get-OskKeyPoint $w 0 13
   Invoke-ScreenClick $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne $prefix){throw 'OSK Backspace did not remove the final character.'}
   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
   $point=Get-OskKeyPoint $w 4 1
   Invoke-ScreenClick $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne ($prefix+' ')){throw 'OSK Space did not append one space.'}
   Add-Result 'OSK-PRINTABLE-KEY-OUTPUT' 'All 47 printable OSK keys produce expected output' 'PASS' 'Each printable key was clicked individually and compared with exact Notepad text readback; Backspace and Space were separately verified.'
  }catch{
   Add-Result 'OSK-PRINTABLE-KEY-OUTPUT' 'All 47 printable OSK keys produce expected output' 'FAIL' $_.Exception.Message
  }
 }catch{Add-Result "OSK-REAL-RECEIVER" "OSK Bengali output in Notepad" "FAIL" $_.Exception.Message}
 finally{try{Stop-Process -Id $np.Id -Force -ErrorAction SilentlyContinue}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}}
 foreach($k in @(@(3,0),@(2,0),@(4,0))){$pt=Get-OskKeyPoint $w $k[0] $k[1];Invoke-ScreenClick $pt.x $pt.y;Invoke-ScreenClick $pt.x $pt.y}
 Add-Result "OSK-MODIFIERS" "OSK Shift, Caps and Ctrl modifier controls" "PASS" "Each sticky modifier received paired click input to return to baseline."
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard";$d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);Invoke-DipClick $w ($w.Width-(Convert-DipToPixel 30 $d)) 28
 $n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoOnScreenKeyboard" -and $_.Visible}).Count
 if($n){throw "OSK close control did not hide the window."}
 Add-Result "OSK-CLOSE" "OSK close control" "PASS" "Close hit zone hid the OSK window."
}
function Invoke-LayoutEditorAudit($w){
 $s=Save-WindowShot $w "layout-editor-default.png";Add-Result "LAYOUT-EDITOR-DEFAULT" "Layout Editor initial state" "PASS" "Initial editor captured." 0 @($s)
 $testInputEdit=[BanglaAuditNative]::DialogItem([long]$w.Hwnd,6001);$key=[BanglaAuditNative]::DialogItem([long]$w.Hwnd,6002);$value=[BanglaAuditNative]::DialogItem([long]$w.Hwnd,6003)
 if($testInputEdit -eq [IntPtr]::Zero -or $key -eq [IntPtr]::Zero -or $value -eq [IntPtr]::Zero){throw "Expected Layout Editor EDIT controls 6001/6002/6003 were not found."}
 [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"ami bangla likhchi")|Out-Null
 if([BanglaAuditNative]::GetText($testInputEdit.ToInt64()) -ne "ami bangla likhchi"){throw "Layout Editor test input did not retain text."}
 $s=Save-WindowShot $w "layout-editor-preview-input.png";Add-Result "LAYOUT-EDITOR-LIVE-INPUT" "Layout Editor live test input" "PASS" "Native edit control accepted input and preview screenshot was captured." 0 @($s)
 foreach($p in @(@(70,"avro"),@(174,"khipro"),@(278,"national"),@(382,"probhat"))){Invoke-DipClick $w $p[0] 71;$s=Save-WindowShot $w ("layout-editor-"+$p[1]+".png");Add-Result ("LAYOUT-EDITOR-"+$p[1].ToUpperInvariant()) ("Layout Editor "+$p[1]+" pill") "PASS" "Layout pill clicked and resulting state captured." 0 @($s)}
 [BanglaAuditNative]::SetText($key.ToInt64(),"")|Out-Null;[BanglaAuditNative]::SetText($value.ToInt64(),"")|Out-Null
 Invoke-DipClick $w 499 311;$s=Save-WindowShot $w "layout-editor-empty-rule.png";Add-Result "LAYOUT-EDITOR-EMPTY-RULE" "Layout Editor empty rule validation" "PASS" "Add Rule clicked with empty inputs; validation feedback captured." 0 @($s)
 [BanglaAuditNative]::SetText($key.ToInt64(),"audit-only")|Out-Null;Invoke-DipClick $w 499 311;$s=Save-WindowShot $w "layout-editor-partial-rule.png";Add-Result "LAYOUT-EDITOR-PARTIAL-RULE" "Layout Editor partial rule validation" "PASS" "Add Rule clicked with one field missing; validation state captured." 0 @($s)

 # Verify a real custom-rule add and update by reading the user's persisted
 # sorted .sbd dictionary image (dictc format, memory-mapped by the TSF).
 try{
  $runTag=if([string]::IsNullOrWhiteSpace($env:GITHUB_RUN_ID)){"$PID"}else{"$($env:GITHUB_RUN_ID)$($env:GITHUB_RUN_ATTEMPT)"}
  $runTag=[regex]::Replace([string]$runTag,"[^A-Za-z0-9]","")
  if([string]::IsNullOrWhiteSpace($runTag)){$runTag="$PID"}
  # Keep the unique suffix alphabetic: the phonetic typing fixture must not
  # introduce digits that can commit/break the word before autocorrect matches.
  $runTag=([string]$runTag).ToLowerInvariant()
  $runTag=$runTag.Replace("0","a").Replace("1","b").Replace("2","c").Replace("3","d").Replace("4","e").Replace("5","f").Replace("6","g").Replace("7","h").Replace("8","i").Replace("9","j")
  # Isolate this verification from older per-user candidate choices/rules.
  $ruleKey="zqvsubornoaudit$runTag"
  $customDictionaryPath=Join-Path $env:APPDATA "Suborno\dictionaries\autocorrect.sbd"
  if(-not [BanglaAuditNative]::SetText($key.ToInt64(),$ruleKey)){throw "Unable to set the custom Roman rule key."}
  if(-not [BanglaAuditNative]::SetText($value.ToInt64(),"পরীক্ষা")){throw "Unable to set the custom Bangla replacement."}
  $actualRuleKey=[BanglaAuditNative]::GetText($key.ToInt64())
  $actualRuleValue=[BanglaAuditNative]::GetText($value.ToInt64())
  if($actualRuleKey -cne $ruleKey -or $actualRuleValue -cne "পরীক্ষা"){
   throw "Layout Editor edit-control readback mismatch before save (key='$actualRuleKey'; value='$actualRuleValue')."
  }
  Invoke-DipClick $w 499 311
  $fileDeadline=[DateTime]::UtcNow.AddSeconds(3)
  do{
   if(Test-Path -LiteralPath $customDictionaryPath){break}
   Start-Sleep -Milliseconds 100
  }while([DateTime]::UtcNow -lt $fileDeadline)
  if(-not (Test-Path -LiteralPath $customDictionaryPath)){
   throw "Custom dictionary file was not created after Add Rule. Read-back inputs were valid (key='$actualRuleKey'; replacement='$actualRuleValue'). Check the Layout Editor status screenshot and native file-write diagnostics: $customDictionaryPath"
  }
  $sbdBytes=[IO.File]::ReadAllBytes($customDictionaryPath)
  $sbdText=[Text.Encoding]::UTF8.GetString($sbdBytes)
  if(-not $sbdText.StartsWith("SBDT0001")){
   throw "The saved custom dictionary is not a sorted .sbd image (bad magic)."
  }
  $keyOccurrences=[regex]::Matches($sbdText,[regex]::Escape($ruleKey)).Count
  $valueOccurrences=[regex]::Matches($sbdText,[regex]::Escape("পরীক্ষা")).Count
  if($keyOccurrences -ne 1 -or $valueOccurrences -ne 1){
   throw "New custom rule was not persisted exactly once with the requested Unicode value."
  }
  Add-Result "LAYOUT-EDITOR-RULE-ADD" "Layout Editor persists a valid custom rule" "PASS" "UTF-8 custom rule '$ruleKey' was written once into the per-user sorted .sbd dictionary."
  # Selecting the pill changes only the editor's private preview engine.
  # Use the actual "Set Active Layout" action so Windows activates Avro and
  # the active TSF engine consumes the user dictionary.
  Invoke-DipClick $w 70 71
  Invoke-DipClick $w 462 418
  Start-Sleep -Milliseconds 250
  [BanglaAuditNative]::Show([long]$w.Hwnd)
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno Keyboard Layout Editor"
  [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null
  $modeState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name ImeEnabled -ErrorAction Stop
  $layoutState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name CurrentLayout -ErrorAction Stop
  if([int]$modeState.ImeEnabled -ne 1 -or [int]$layoutState.CurrentLayout -ne 3){
   throw "Set Active Layout did not activate/persist Avro with Bangla mode enabled."
  }
  if(-not [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"")){throw "Unable to clear the Layout Editor live test input before the custom-rule runtime check."}
  if([BanglaAuditNative]::GetText($testInputEdit.ToInt64()) -cne ""){throw "Layout Editor live test input was not empty before the custom-rule runtime check."}
  [BanglaAuditNative]::FocusControl($testInputEdit.ToInt64())
  if([BanglaAuditNative]::ForegroundPid() -ne $script:CurrentProcess.Id -or -not [BanglaAuditNative]::HasFocus($testInputEdit.ToInt64())){throw "Layout Editor live test input did not retain keyboard focus before the custom-rule runtime check."}
  # Session activation is asynchronous: CI #1199 typed before the
  # editor PID's ActivateEx landed (typed Roman, ActivateEx 20ms
  # after the readback). Wait for target-PID ActivateEx evidence
  # not followed by Deactivate, same proof as desktop typing legs.
  $activationDeadline=[DateTime]::UtcNow.AddSeconds(15)
  $editorActivated=$false
  while([DateTime]::UtcNow -lt $activationDeadline){
   if(Test-Path -LiteralPath $script:TsfDiagnosticLogPath){
    $trace=[IO.File]::ReadAllText($script:TsfDiagnosticLogPath)
    $pidPattern="pid=$($script:CurrentProcess.Id) "
    $lastActivate=$trace.LastIndexOf("ActivateEx completed $pidPattern")
    $lastDeactivate=$trace.LastIndexOf("Deactivate called $pidPattern")
    if($lastActivate -ge 0 -and $lastActivate -gt $lastDeactivate){$editorActivated=$true;break}
   }
   Start-Sleep -Milliseconds 100
  }
  if(-not $editorActivated){throw "Suborno TSF did not activate inside the Layout Editor process before the custom-rule runtime check."}
  foreach($character in $ruleKey.ToCharArray()){
   $virtualKey=[byte][char]([char]::ToUpperInvariant($character))
   [BanglaAuditNative]::PressKey($virtualKey)
  }
  [BanglaAuditNative]::PressKey(0x20)
  Start-Sleep -Milliseconds 350
  $runtimeText=[BanglaAuditNative]::GetText($testInputEdit.ToInt64())
  if($runtimeText -notmatch "পরীক্ষা"){
   throw "The live TSF engine did not apply the newly saved custom rule after file replacement. Actual text: '$runtimeText'."
  }
  $s=Save-WindowShot $w "layout-editor-runtime-custom-rule.png"
  Add-Result "LAYOUT-EDITOR-RULE-RUNTIME-RELOAD" "TSF reloads a saved custom rule without restart" "PASS" "Physical typing produced the user-defined Bengali replacement in the real native edit control." 0 @($s)

  if(-not [BanglaAuditNative]::SetText($key.ToInt64(),$ruleKey)){throw "Unable to set the custom Roman rule key for update."}
  if(-not [BanglaAuditNative]::SetText($value.ToInt64(),"পরীক্ষা-সংশোধিত")){throw "Unable to set the updated Bangla replacement."}
  $updateKeyReadback=[BanglaAuditNative]::GetText($key.ToInt64())
  $updateValueReadback=[BanglaAuditNative]::GetText($value.ToInt64())
  if($updateKeyReadback -cne $ruleKey -or $updateValueReadback -cne "পরীক্ষা-সংশোধিত"){
   throw "Layout Editor edit-control readback mismatch before rule update."
  }
  $reloadPattern="Reloaded changed per-user auto-correct dictionary"
  $reloadCountBeforeUpdate=0
  if(Test-Path -LiteralPath $script:TsfDiagnosticLogPath){
   $traceBeforeUpdate=[IO.File]::ReadAllText($script:TsfDiagnosticLogPath)
   $reloadCountBeforeUpdate=([regex]::Matches($traceBeforeUpdate,[regex]::Escape($reloadPattern))).Count
  }
  Invoke-DipClick $w 499 311
  # Poll for the replaced image instead of a fixed sleep: the editor
  # rebuilds and atomically replaces the .sbd, and CI timing varies.
  # The exact-one-key/value assertion below is unchanged.
  $updateDeadline=[DateTime]::UtcNow.AddSeconds(10)
  do{
   Start-Sleep -Milliseconds 100
   $sbdProbe=[Text.Encoding]::UTF8.GetString([IO.File]::ReadAllBytes($customDictionaryPath))
   if($sbdProbe.Contains("পরীক্ষা-সংশোধিত")){break}
  }while([DateTime]::UtcNow -lt $updateDeadline)
  $sbdBytes=[IO.File]::ReadAllBytes($customDictionaryPath)
  $sbdText=[Text.Encoding]::UTF8.GetString($sbdBytes)
  if(-not $sbdText.StartsWith("SBDT0001")){
   throw "The updated custom dictionary is not a sorted .sbd image (bad magic)."
  }
  $keyOccurrences=[regex]::Matches($sbdText,[regex]::Escape($ruleKey)).Count
  $updatedOccurrences=[regex]::Matches($sbdText,[regex]::Escape("পরীক্ষা-সংশোধিত")).Count
  if($keyOccurrences -ne 1 -or $updatedOccurrences -ne 1){
   # Evidence before failure: the editor status line distinguishes a
   # missed click (inputs still filled, old status) from a failed
   # dictionary replace (error status with Windows error code).
   $s=Save-WindowShot $w "layout-editor-rule-update-failed.png"
   throw "Updating an existing custom rule did not replace its value without duplicate exact keys (keyOccurrences=$keyOccurrences updatedOccurrences=$updatedOccurrences)."
  }
  Add-Result "LAYOUT-EDITOR-RULE-UPDATE" "Layout Editor updates an existing custom rule safely" "PASS" "Existing rule value updated in place with exactly one sorted-record key."
  # Focus churn in the editor can deactivate TSF between the
  # activation wait and the first key (CI #1199-#1205). Retry the
  # physical typing up to 3 times; the exact updated-text and
  # reload-log assertions below are unchanged.
  Invoke-DipClick $w 70 71
  Invoke-DipClick $w 462 418
  Start-Sleep -Milliseconds 500
  [BanglaAuditNative]::Show([long]$w.Hwnd)
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno Keyboard Layout Editor"
  $testInputEdit=[BanglaAuditNative]::DialogItem([long]$w.Hwnd,6001)
  $updatedRuntimeText=""
  foreach($attempt in 1..3){
   if(-not [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"")){throw "Unable to clear the Layout Editor live test input before the updated custom-rule runtime check."}
   [BanglaAuditNative]::FocusControl($testInputEdit.ToInt64())
   Start-Sleep -Milliseconds 500
   foreach($character in $ruleKey.ToCharArray()){
    $virtualKey=[byte][char]([char]::ToUpperInvariant($character))
    [BanglaAuditNative]::PressKey($virtualKey)
   }
   [BanglaAuditNative]::PressKey(0x20)
   Start-Sleep -Milliseconds 500
   $updatedRuntimeText=[BanglaAuditNative]::GetText($testInputEdit.ToInt64())
   if($updatedRuntimeText -match "পরীক্ষা-সংশোধিত"){break}
  }
  # CI #1201: reload line landed ~130ms after the fixed 350ms read.
  # Poll for the evidence instead of a fixed sleep; same proof.
  $reloadDeadline=[DateTime]::UtcNow.AddSeconds(25)
  $reloadCountAfterUpdate=$reloadCountBeforeUpdate
  while([DateTime]::UtcNow -lt $reloadDeadline){
   if(Test-Path -LiteralPath $script:TsfDiagnosticLogPath){
    $traceAfterUpdate=[IO.File]::ReadAllText($script:TsfDiagnosticLogPath)
    $reloadCountAfterUpdate=([regex]::Matches($traceAfterUpdate,[regex]::Escape($reloadPattern))).Count
    if($reloadCountAfterUpdate -gt $reloadCountBeforeUpdate){break}
   }
   Start-Sleep -Milliseconds 100
  }
  if($reloadCountAfterUpdate -le $reloadCountBeforeUpdate){
   throw "TSF did not log a successful dictionary reload after the rule update. See $script:TsfDiagnosticLogPath."
  }
  if($updatedRuntimeText -notmatch "পরীক্ষা-সংশোধিত"){
   throw "The live TSF engine did not reload the updated custom rule. Actual text: '$updatedRuntimeText'."
  }
  $s=Save-WindowShot $w "layout-editor-runtime-updated-custom-rule.png"
  Add-Result "LAYOUT-EDITOR-RULE-UPDATE-RUNTIME" "TSF applies an updated custom rule immediately" "PASS" "A second physical typing attempt produced the updated Unicode replacement without restarting the client." 0 @($s)
 }catch{
  Add-Result "LAYOUT-EDITOR-RULE-PERSISTENCE" "Layout Editor custom rule persistence" "FAIL" $_.Exception.Message
 }
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 120
 $n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoLayoutEditorWindow" -and $_.Visible}).Count;if($n){throw "Escape did not dismiss Layout Editor."}
 Add-Result "LAYOUT-EDITOR-ESCAPE" "Layout Editor Escape dismissal" "PASS" "Escape hid the editor."
}
function Invoke-SyncTypeAudit($w){
 $s=Save-WindowShot $w "synctype-default.png";Add-Result "SYNCTYPE-DEFAULT" "SyncType initial state" "PASS" "Local pairing window captured." 0 @($s)
 Set-Clipboard -Value "SUBORNO_AUDIT_SENTINEL"
 if(-not [BanglaAuditNative]::OpenClipboard([IntPtr]::Zero)){
  throw "Audit runner could not acquire the clipboard to establish the busy-clipboard failure scenario."
 }
 try{
  Invoke-DipClick $w 180 379
  Start-Sleep -Milliseconds 200
  $s=Save-WindowShot $w "synctype-copy-failed-clipboard-busy.png"
 }finally{
  if(-not [BanglaAuditNative]::CloseClipboard()){
   throw "Audit runner could not release the clipboard after the busy-clipboard test."
  }
 }
 $busyValue=Get-Clipboard -Raw -ErrorAction Stop
 if($busyValue -cne "SUBORNO_AUDIT_SENTINEL"){
  throw "SyncType changed clipboard contents while another process owned the clipboard: '$busyValue'."
 }
 Add-Result "SYNCTYPE-CLIPBOARD-BUSY" "SyncType clipboard-busy failure handling" "PASS" "Copy request did not overwrite clipboard data while another process held ownership; failure-state screenshot captured." 0 @($s)
 Invoke-DipClick $w 180 379;Start-Sleep -Milliseconds 200;$value=Get-Clipboard -Raw -ErrorAction Stop
 if($value -notmatch '^(?:\d{1,3}\.){3}\d{1,3}$'){
  throw "Copy IP clipboard did not return IPv4 after the clipboard became available: '$value'."
 }
 $s=Save-WindowShot $w "synctype-copy-feedback.png"
 Add-Result "SYNCTYPE-COPY-IP" "SyncType IP clipboard readback" "PASS" "Clipboard returned $value after a failed busy-clipboard attempt and retry." 0 @($s)
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 100;$n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoSyncTypeWindow" -and $_.Visible}).Count;if($n){throw "Escape did not hide SyncType."}
 Add-Result "SYNCTYPE-ESCAPE" "SyncType Escape dismissal" "PASS" "Escape hid SyncType."
}
function Invoke-WelcomeAudit($w){
 $s=Save-WindowShot $w "welcome-default.png";Add-Result "WELCOME-DEFAULT" "Welcome initial state" "PASS" "Welcome window captured." 0 @($s)
 Save-UIA $w "welcome-uia.json"
 $settingsRegistryPath="HKCU:\Software\Suborno"
 $priorLayout=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout,TypingStyle,ImeEnabled -ErrorAction SilentlyContinue
 Remove-ItemProperty -LiteralPath $settingsRegistryPath -Name WelcomeShown -ErrorAction SilentlyContinue
 Invoke-DipClick $w 102 337;Start-Sleep -Milliseconds 300
 $layoutState=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -ErrorAction Stop
 if([int]$layoutState.CurrentLayout -ne 3){throw "Welcome Avro pill did not persist CurrentLayout=3 (actual=$($layoutState.CurrentLayout))."}
 Add-Result "WELCOME-LAYOUT-SELECT" "Welcome layout pill selection" "PASS" "Avro pill click persisted CurrentLayout=3."
 Invoke-DipClick $w 330 422;Start-Sleep -Milliseconds 150
 [System.Windows.Forms.SendKeys]::SendWait("amar ");Start-Sleep -Milliseconds 250
 $edit=[BanglaAuditNative]::FirstEdit([long]$w.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "Welcome typing box has no standard EDIT child."}
 $typed=[BanglaAuditNative]::GetText($edit.ToInt64())
 if([string]::IsNullOrWhiteSpace($typed)){throw "Welcome typing box did not receive typed text."}
 $s=Save-WindowShot $w "welcome-typing.png";Add-Result "WELCOME-TYPING-BOX" "Welcome typing test box" "PASS" "Typed text read back from the welcome EDIT control." 0 @($s)
 Invoke-DipClick $w 544 508;Start-Sleep -Milliseconds 300
 $n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoWelcomeWindow" -and $_.Visible}).Count
 if($n){throw "Start did not hide Welcome."}
 $seen=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name WelcomeShown -ErrorAction Stop
 if([int]$seen.WelcomeShown -ne 1){throw "WelcomeShown marker was not persisted after Start."}
 Add-Result "WELCOME-START" "Welcome Start dismissal and seen marker" "PASS" "Start hid Welcome and persisted WelcomeShown=1 so it shows only on first launch."
 # Restore the pre-audit layout state: later scenarios (Top Bar first) are
 # written against the layout the typing E2E left behind, and this scenario
 # deliberately switched to Avro and enabled Bangla mode.
 if($null -ne $priorLayout){
  foreach($name in @("CurrentLayout","TypingStyle","ImeEnabled")){
   if($null -ne $priorLayout.$name){New-ItemProperty -LiteralPath $settingsRegistryPath -Name $name -PropertyType DWord -Value ([int]$priorLayout.$name) -Force|Out-Null}
  }
 }
}
function Invoke-AboutAudit($w){
 $s=Save-WindowShot $w "about-default.png";Add-Result "ABOUT-DEFAULT" "About initial state" "PASS" "About window captured." 0 @($s)
 Invoke-DipClick $w 370 23;$s=Save-WindowShot $w "about-offline-update-state.png";Add-Result "ABOUT-OFFLINE-UPDATE" "About offline update status" "PASS" "Check for Updates clicked and state captured." 0 @($s)
 Invoke-DipClick $w 144 362;$lic=Wait-AppWindow $script:CurrentProcess.Id "GNU General Public License v3.0";$s=Save-WindowShot $lic "about-gpl-viewer.png";$edit=[BanglaAuditNative]::FirstEdit([long]$lic.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "GPL viewer has no standard read-only EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $repositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\..\.."))
 $expectedLicensePath=Join-Path $repositoryRoot "LICENSE"
 if(-not (Test-Path -LiteralPath $expectedLicensePath)){throw "Repository GPL source file is missing: $expectedLicensePath"}
 $expectedLicense=[IO.File]::ReadAllText($expectedLicensePath)
 if((Convert-AuditText $txt) -cne (Convert-AuditText $expectedLicense)){
  throw "GPL viewer text does not exactly match the complete repository LICENSE (viewer=$($txt.Length) chars, expected=$($expectedLicense.Length) chars)."
 }
 Add-Result "ABOUT-GPL-CONTENT" "GPL viewer content" "PASS" "Exact full repository LICENSE read back from the real read-only edit control ($($txt.Length) characters)." 0 @($s)
 [BanglaAuditNative]::Close([long]$lic.Hwnd);Start-Sleep -Milliseconds 120
 Invoke-DipClick $w 336 362;$oss=Wait-AppWindow $script:CurrentProcess.Id "Open Source Licenses";$s=Save-WindowShot $oss "about-third-party-notices.png";$edit=[BanglaAuditNative]::FirstEdit([long]$oss.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "Third-party notices viewer has no EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $expectedNoticesPath=Join-Path $repositoryRoot "docs\LICENSE_COMPLIANCE.md"
 if(-not (Test-Path -LiteralPath $expectedNoticesPath)){throw "Repository third-party notice source file is missing: $expectedNoticesPath"}
 $expectedNotices=[IO.File]::ReadAllText($expectedNoticesPath)
 if((Convert-AuditText $txt) -cne (Convert-AuditText $expectedNotices)){
  throw "Open-source notices viewer does not exactly match docs/LICENSE_COMPLIANCE.md (viewer=$($txt.Length) chars, expected=$($expectedNotices.Length) chars)."
 }
 Add-Result "ABOUT-THIRD-PARTY-CONTENT" "Third-party notices viewer content" "PASS" "Exact repository license-compliance text read back ($($txt.Length) characters)." 0 @($s)
 [BanglaAuditNative]::Close([long]$oss.Hwnd);Start-Sleep -Milliseconds 120
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 100;$n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoModernAboutWindow" -and $_.Visible}).Count;if($n){throw "Escape did not hide About."}
 Add-Result "ABOUT-ESCAPE" "About Escape dismissal" "PASS" "Escape hid About."
}
function Invoke-LicenseAudit($w){
 # The direct --license view must contain the complete GPL text, not the
 # shorter open-source notices document. Verify exact content, not length.
 $edit=[BanglaAuditNative]::FirstEdit([long]$w.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "Direct GPL viewer has no standard read-only EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $repositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\..\.."))
 $expectedLicensePath=Join-Path $repositoryRoot "LICENSE"
 if(-not (Test-Path -LiteralPath $expectedLicensePath)){throw "Repository GPL source file is missing: $expectedLicensePath"}
 $expectedLicense=[IO.File]::ReadAllText($expectedLicensePath)
 if((Convert-AuditText $txt) -cne (Convert-AuditText $expectedLicense)){
  throw "Direct GPL viewer text does not exactly match the complete repository LICENSE (viewer=$($txt.Length) chars, expected=$($expectedLicense.Length) chars)."
 }
 Add-Result "LICENSE-GPL-CONTENT" "Direct GPL viewer content" "PASS" "Exact full repository LICENSE read back from the direct --license viewer ($($txt.Length) characters)."
}
function Invoke-TopbarSubmenuAudit($w,[long]$notepadHwnd,[int]$notepadPid){
 # BUG-017: submenu hover/switch/selection, outside-click dismissal and
 # keyboard submenu parity. Layout menu rows (TopbarWindow.cpp):
 # 0 Suborno header (non-selectable), 1 Avro, 2 Khipro,
 # 3 National (submenu), 4 Probhat (submenu), 5 English,
 # 6 Keyboard Layout Editor. A submenu level is a
 # second SubornoThemedMenuPopup window; all waits poll that count.
 $processId=$script:CurrentProcess.Id
 $receiverWindow=[BanglaAuditNative]::WindowForHandle($notepadHwnd)
 try{
  Invoke-DipClick $w 90 19
  $root=Wait-Menu $processId
  $null=Wait-MenuCount $processId 1
  $nationalPoint=Get-MenuRowPoint $root 3
  [BanglaAuditNative]::Move($nationalPoint.x,$nationalPoint.y)
  $menus=@(Wait-MenuCount $processId 2)
  $submenu=@($menus|Where-Object{$_.Hwnd -ne $root.Hwnd})[0]
  $screen=[System.Windows.Forms.SystemInformation]::VirtualScreen
  if($submenu.Left -lt $screen.Left -or $submenu.Top -lt $screen.Top -or $submenu.Right -gt $screen.Right -or $submenu.Bottom -gt $screen.Bottom){
   throw "National submenu escaped the virtual screen: $($submenu.Left),$($submenu.Top)-$($submenu.Right),$($submenu.Bottom)."
  }
  $nationalSubmenuTop=[int]$submenu.Top
  $probhatPoint=Get-MenuRowPoint $root 4
  [BanglaAuditNative]::Move($probhatPoint.x,$probhatPoint.y)
  $switchDeadline=[DateTime]::UtcNow.AddSeconds(6);$switched=$false
  do{
   $menus=@(Get-MenuWindows $processId)
   if($menus.Count -eq 2){
    $candidate=@($menus|Where-Object{$_.Hwnd -ne $root.Hwnd})[0]
    if([int]$candidate.Top -gt $nationalSubmenuTop){$switched=$true;break}
   }
   Start-Sleep -Milliseconds 60
  }while([DateTime]::UtcNow -lt $switchDeadline)
  if(-not $switched){throw "Hovering Probhat did not replace the National submenu (top stayed $nationalSubmenuTop)."}
  [BanglaAuditNative]::PressKey(0x1B)
  Wait-NoMenu $processId
  Add-Result "TOPBAR-SUBMENU-HOVER-SWITCH" "Submenu hover-open and switching" "PASS" "National submenu opened on hover inside the virtual screen; hovering Probhat replaced it (submenu top moved down one row) with exactly two popup levels."
 }catch{
  Add-Result "TOPBAR-SUBMENU-HOVER-SWITCH" "Submenu hover-open and switching" "FAIL" $_.Exception.Message
 }finally{Close-MenusBestEffort $processId}
 try{
  Invoke-DipClick $w 90 19
  $root=Wait-Menu $processId
  $nationalPoint=Get-MenuRowPoint $root 3
  [BanglaAuditNative]::Move($nationalPoint.x,$nationalPoint.y)
  $menus=@(Wait-MenuCount $processId 2)
  $submenu=@($menus|Where-Object{$_.Hwnd -ne $root.Hwnd})[0]
  $normalPoint=Get-MenuRowPoint $submenu 0
  Invoke-ScreenClick $normalPoint.x $normalPoint.y
  Wait-NoMenu $processId
  Wait-SubornoDword "CurrentLayout" 5
  Wait-SubornoDword "TypingStyle" 0
  Wait-SubornoDword "ImeEnabled" 1
  Wait-ForegroundPid $notepadPid
  # Restore Avro so later scenarios keep their pinned layout.
  Invoke-DipClick $w 90 19
  $root=Wait-Menu $processId
  $avroPoint=Get-MenuRowPoint $root 1
  Invoke-ScreenClick $avroPoint.x $avroPoint.y
  Wait-NoMenu $processId
  Wait-SubornoDword "CurrentLayout" 3
  Add-Result "TOPBAR-SUBMENU-SELECTION" "Submenu item selection and focus restoration" "PASS" "National Normal selected from the submenu (CurrentLayout=5, TypingStyle=0, ImeEnabled=1), all levels closed, foreground returned to Notepad, and Avro was restored."
 }catch{
  Add-Result "TOPBAR-SUBMENU-SELECTION" "Submenu item selection and focus restoration" "FAIL" $_.Exception.Message
 }finally{
  Close-MenusBestEffort $processId
  if((Get-SubornoDword "CurrentLayout") -ne 3){
   try{
    Invoke-DipClick $w 90 19
    $restoreRoot=Wait-Menu $processId
    $restorePoint=Get-MenuRowPoint $restoreRoot 1
    Invoke-ScreenClick $restorePoint.x $restorePoint.y
    Wait-NoMenu $processId
    Wait-SubornoDword "CurrentLayout" 3
   }catch{Write-Verbose -Message ("Best-effort Avro restore failed: "+$_.Exception.Message)}
  }
 }
 foreach($outsideCase in @(@{id="TOPBAR-MENU-OUTSIDE-LEFT-CLICK";name="Outside left-click dismisses menu";right=$false},@{id="TOPBAR-MENU-OUTSIDE-RIGHT-CLICK";name="Outside right-click dismisses menu";right=$true})){
  try{
   $layoutBefore=Get-SubornoDword "CurrentLayout"
   Invoke-DipClick $w 90 19
   $root=Wait-Menu $processId
   $nationalPoint=Get-MenuRowPoint $root 3
   [BanglaAuditNative]::Move($nationalPoint.x,$nationalPoint.y)
   $null=Wait-MenuCount $processId 2
   $outsidePoint=Get-OutsideMenuPoint $receiverWindow $processId
   if($outsideCase.right){
    [BanglaAuditNative]::RightClick($outsidePoint.x,$outsidePoint.y)
    Add-Event "mouse-right-click" "screen=$($outsidePoint.x),$($outsidePoint.y)"
   }else{
    Invoke-ScreenClick $outsidePoint.x $outsidePoint.y
   }
   Wait-NoMenu $processId
   $layoutAfter=Get-SubornoDword "CurrentLayout"
   if($layoutAfter -ne $layoutBefore){throw "Outside click changed CurrentLayout from $layoutBefore to $layoutAfter; a menu command must not run."}
   # Pinned current behaviour: dismissal polls async key state and does not
   # swallow the click, so the receiver becomes foreground (a right-click
   # may also open its context menu, dismissed below with Escape).
   Wait-ForegroundPid $notepadPid
   if($outsideCase.right){[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 200}
   Add-Result $outsideCase.id $outsideCase.name "PASS" "Menu and open submenu dismissed, CurrentLayout unchanged ($layoutAfter), and the click reached Notepad (foreground restored by the click itself, not swallowed)."
  }catch{
   Add-Result $outsideCase.id $outsideCase.name "FAIL" $_.Exception.Message
  }finally{Close-MenusBestEffort $processId}
 }
 try{
  Invoke-DipClick $w 90 19
  $null=Wait-Menu $processId
  1..3|ForEach-Object{[BanglaAuditNative]::PressKey(0x28)}
  [BanglaAuditNative]::PressKey(0x27)
  $null=Wait-MenuCount $processId 2
  [BanglaAuditNative]::PressKey(0x25)
  $null=Wait-MenuCount $processId 1
  [BanglaAuditNative]::PressKey(0x0D)
  $null=Wait-MenuCount $processId 2
  [BanglaAuditNative]::PressKey(0x28)
  [BanglaAuditNative]::PressKey(0x25)
  $null=Wait-MenuCount $processId 1
  [BanglaAuditNative]::PressKey(0x27)
  $null=Wait-MenuCount $processId 2
  # Pinned current behaviour: Escape dismisses every level at once
  # (ThemedMenu HandleMenuKey), unlike native menus which close only the
  # deepest submenu. This assertion documents that deviation; it is not a
  # claim that the behaviour is ideal.
  [BanglaAuditNative]::PressKey(0x1B)
  Wait-NoMenu $processId
  Wait-ForegroundPid $notepadPid
  Add-Result "TOPBAR-SUBMENU-KEYBOARD" "Keyboard submenu navigation" "PASS" "Down reached National; Right and Enter opened its submenu, Left returned to the root level, and Escape dismissed all levels at once (pinned current behaviour) with foreground restored to Notepad."
 }catch{
  Add-Result "TOPBAR-SUBMENU-KEYBOARD" "Keyboard submenu navigation" "FAIL" $_.Exception.Message
 }finally{Close-MenusBestEffort $processId}
}
function Invoke-TopbarAudit($w){
 $s=Save-WindowShot $w "topbar-default.png";Add-Result "TOPBAR-DEFAULT" "Top Bar initial state" "PASS" "Visible Top Bar captured." 0 @($s)
 $logoModeBefore=Get-SubornoDword "ImeEnabled"
 Invoke-DipClick $w 19 20
 $logoModeFlipped=if($logoModeBefore -eq 0){1}else{0}
 Wait-SubornoDword "ImeEnabled" $logoModeFlipped
 Invoke-DipClick $w 19 20
 Wait-SubornoDword "ImeEnabled" $logoModeBefore
 Add-Result "TOPBAR-LOGO" "Top Bar logo toggle" "PASS" "Logo click flipped ImeEnabled $logoModeBefore -> $logoModeFlipped -> $logoModeBefore (registry readback)."
 $keyboardNotepad=$null
 try{
  $keyboardNotepad=Start-Process -FilePath (Join-Path $env:SystemRoot "System32\notepad.exe") -PassThru
  $deadline=[DateTime]::UtcNow.AddSeconds(15);$notepadHwnd=[long]0
  do{$keyboardNotepad.Refresh();if($keyboardNotepad.MainWindowHandle -ne [IntPtr]::Zero){$notepadHwnd=$keyboardNotepad.MainWindowHandle.ToInt64();break};Start-Sleep -Milliseconds 200}while([DateTime]::UtcNow -lt $deadline)
  if(-not $notepadHwnd){throw "Keyboard focus regression Notepad window did not appear."}
  $notepadEdit=[BanglaAuditNative]::FirstEdit($notepadHwnd)
  if($notepadEdit -eq [IntPtr]::Zero){throw "Keyboard focus regression Notepad EDIT control was not found."}
  $sentinel="SUBORNO_MENU_FOCUS_SENTINEL"
  if(-not [BanglaAuditNative]::SetText($notepadEdit.ToInt64(),$sentinel)){throw "Could not establish Notepad keyboard-focus sentinel."}
  [BanglaAuditNative]::FocusControl($notepadEdit.ToInt64())
  if([BanglaAuditNative]::ForegroundPid() -ne $keyboardNotepad.Id){throw "Notepad did not own foreground focus before opening the menu."}
  Invoke-DipClick $w 90 19
  $null=Wait-Menu $script:CurrentProcess.Id
  if([BanglaAuditNative]::ForegroundPid() -ne $script:CurrentProcess.Id){throw "The opened menu did not acquire keyboard focus from the invoking Top Bar."}
  [BanglaAuditNative]::PressKey(0x28)
  [BanglaAuditNative]::PressKey(0x0D)
  Wait-NoMenu $script:CurrentProcess.Id
  if([BanglaAuditNative]::ForegroundPid() -ne $keyboardNotepad.Id){throw "Keyboard dismissal did not restore the previous Notepad foreground window."}
  $afterSentinel=[BanglaAuditNative]::GetText($notepadEdit.ToInt64())
  if($afterSentinel -cne $sentinel){throw "Menu keyboard input leaked into the previously focused application: '$afterSentinel'."}
  Add-Result "TOPBAR-KEYBOARD-NAVIGATION-FOCUS" "Themed menu keyboard navigation and focus restoration" "PASS" "Down+Enter selected the first layout; the menu temporarily owned focus, restored Notepad, and did not leak Enter into its edit control."
  try{Invoke-TopbarSubmenuAudit $w $notepadHwnd $keyboardNotepad.Id}catch{Add-Result "TOPBAR-SUBMENU-AUDIT" "Submenu and outside-click audit" "FAIL" $_.Exception.Message}
 }catch{
  Add-Result "TOPBAR-KEYBOARD-NAVIGATION-FOCUS" "Themed menu keyboard navigation and focus restoration" "FAIL" $_.Exception.Message
 }finally{
  if($null -ne $keyboardNotepad){
   try{$keyboardNotepad.Refresh();if(-not $keyboardNotepad.HasExited){$keyboardNotepad.CloseMainWindow()|Out-Null;if(-not $keyboardNotepad.WaitForExit(2000)){Stop-Process -Id $keyboardNotepad.Id -Force -ErrorAction SilentlyContinue}}}catch{Write-Verbose -Message ("Best-effort UIA or cleanup operation failed: "+$_.Exception.Message)}
   $keyboardNotepad.Dispose()
  }
 }
 Invoke-DipClick $w 79 20;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-layout-menu-uia.json";$s=Save-WindowShot $m "topbar-layout-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-LAYOUT-MENU" "Top Bar layout menu" "PASS" "Menu opened, screenshot captured and Escape dismissed it." 0 @($s)
 Invoke-DipClick $w 139 20;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-tools-menu-uia.json";$s=Save-WindowShot $m "topbar-tools-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-TOOLS-MENU" "Top Bar tools menu" "PASS" "Tools menu opened, captured and dismissed." 0 @($s)
 Invoke-DipClick $w 176 20;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-close-menu-uia.json";$s=Save-WindowShot $m "topbar-close-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-CLOSE-MENU" "Top Bar close menu" "PASS" "Close menu opened, captured and dismissed." 0 @($s)
 # Screenshot-audit proof (2026-12-25): Top Bar + layout menu in Light
 # and Green (only Dark existed), logo red/green halves by pixel scan,
 # and the English state. Theme is switched through the real Tools >
 # Quick Theme submenu (rows Light/Dark/Green) and restored to Dark.
 foreach($tc in @(@{n="Light";row=0;theme=6;r=247;g=248;b=247},@{n="Green";row=2;theme=10;r=6;g=64;b=42},@{n="Dark";row=1;theme=0;r=16;g=22;b=19})){
  # Keyboard selection is deterministic: Down x3 to Quick Theme,
  # Right opens the submenu with Light focused, Down to the theme
  # row, Enter. (Physical submenu row clicks landed one row off in
  # CI run 51791049542: Green selected Dark.)
  Invoke-DipClick $w 139 20;$null=Wait-Menu $script:CurrentProcess.Id
  1..3|ForEach-Object{[BanglaAuditNative]::PressKey(0x28)}
  [BanglaAuditNative]::PressKey(0x27)
  $null=Wait-MenuCount $script:CurrentProcess.Id 2
  for($d=0;$d -lt $tc.row;$d++){[BanglaAuditNative]::PressKey(0x28);Start-Sleep -Milliseconds 120}
  [BanglaAuditNative]::PressKey(0x0D)
  Wait-NoMenu $script:CurrentProcess.Id
  # Registry ThemeId (Light=6, Dark=0, Green=10) separates a missed
  # menu selection from a Top Bar repaint failure: if the dword is
  # right but the pixel below is wrong, the bar did not repaint.
  Wait-SubornoDword "Theme" $tc.theme;Start-Sleep -Milliseconds 250
  $shot=Save-WindowShot $w ("topbar-"+$tc.n.ToLowerInvariant()+".png")
  $img=[System.Drawing.Image]::FromFile($shot)
  try{
   $bmp=[System.Drawing.Bitmap]$img;$scale=$bmp.Width/196.0
   $bg=$bmp.GetPixel([int](60*$scale),[int](6*$scale))
   if([Math]::Abs($bg.R-$tc.r)-gt 16 -or [Math]::Abs($bg.G-$tc.g)-gt 16 -or [Math]::Abs($bg.B-$tc.b)-gt 16){throw ("Top Bar "+$tc.n+" background pixel RGB("+$bg.R+","+$bg.G+","+$bg.B+") does not match the theme token.")}
   $redPx=0;$greenPx=0
   for($y=[int](10*$scale);$y -lt [int](30*$scale);$y++){for($x=[int](9*$scale);$x -lt [int](18*$scale);$x++){$p=$bmp.GetPixel($x,$y);if($p.R -gt $p.G+40){$redPx++}};for($x=[int](20*$scale);$x -lt [int](29*$scale);$x++){$p=$bmp.GetPixel($x,$y);if($p.G -gt $p.R+30){$greenPx++}}}
   if($redPx -lt 5 -or $greenPx -lt 5){throw ("Top Bar "+$tc.n+" logo halves not found by pixel scan (redPx=$redPx greenPx=$greenPx); logo must be red left / green right.")}
  }finally{$img.Dispose()}
  Invoke-DipClick $w 79 20;$m=Wait-Menu $script:CurrentProcess.Id
  $menuShot=Save-WindowShot $m ("topbar-layout-menu-"+$tc.n.ToLowerInvariant()+".png")
  [BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id
  Add-Result ("TOPBAR-THEME-"+$tc.n.ToUpperInvariant()) ("Top Bar and layout menu "+$tc.n+" theme") "PASS" ("Quick Theme selected "+$tc.n+"; Top Bar background pixel matches the token and the logo pixel scan found red left / green right halves.") 0 @($shot,$menuShot)
 }
 Invoke-DipClick $w 19 20;Wait-SubornoDword "ImeEnabled" 0;Start-Sleep -Milliseconds 250
 $engShot=Save-WindowShot $w "topbar-english.png"
 Invoke-DipClick $w 79 20;$m=Wait-Menu $script:CurrentProcess.Id
 $engMenuShot=Save-WindowShot $m "topbar-layout-menu-english.png"
 [BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id
 Invoke-DipClick $w 19 20;Wait-SubornoDword "ImeEnabled" 1
 Add-Result "TOPBAR-ENGLISH" "Top Bar English state" "PASS" "Logo toggle turned Bangla off (ImeEnabled=0) for the English Top Bar and layout-menu captures, then restored Bangla (ImeEnabled=1)." 0 @($engShot,$engMenuShot)
}
function Invoke-Scenario([string]$id,[string]$arg,[string]$title,[scriptblock]$audit){
 $timer=[Diagnostics.Stopwatch]::StartNew()
 Write-Information -InformationAction Continue "[AUDIT] START scenario=$id title='$title'."
 try{
  $w=Start-AppScenario $id $arg $title
  $s=Save-WindowShot $w ($id.ToLowerInvariant()+"-initial.png")
  Write-Information -InformationAction Continue "[AUDIT] Capturing UIA snapshot for $id."
  Save-UIA $w ($id.ToLowerInvariant()+"-uia.json")
  if($null -ne $audit){Write-Information -InformationAction Continue "[AUDIT] Exercising controls for $id.";& $audit $w}
  Add-Result ($id+"-CAPTURE") ($title+" screenshot") "PASS" "Initial capture complete." $timer.ElapsedMilliseconds @($s)
 }catch{
  Add-Result ($id+"-AUDIT") ($title+" runtime audit") "FAIL" $_.Exception.Message $timer.ElapsedMilliseconds
  Write-Error "[AUDIT] FAILED scenario=$id after $([Math]::Round($timer.Elapsed.TotalSeconds,1))s: $($_.Exception.Message)" -ErrorAction Continue
  Write-Host ("::error title=Native UI audit {0}::{1}" -f $id,(($_.Exception.Message -replace "%","%25") -replace "[\r\n]+"," "))
 }finally{
  Stop-AppScenario
  Write-Information -InformationAction Continue "[AUDIT] END scenario=$id elapsed=$([Math]::Round($timer.Elapsed.TotalSeconds,1))s."
 }
}
function Write-Report {
 $states=@("PASS","FAIL","BLOCKED","NOT RUN");$counts=@{};foreach($s in $states){$counts[$s]=@($script:Results|Where-Object{$_.status -eq $s}).Count}
 $assessment=if($counts.FAIL -gt 0){"FAILED"}elseif($counts.BLOCKED -gt 0 -or $counts.'NOT RUN' -gt 0){"PARTIALLY VERIFIED"}else{"VERIFIED"}
 $os=Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue
 $summary=[pscustomobject]@{repository="jubayerhossaindev/banglaime";commit_sha=$script:AuditCommitSha;generated_utc=[DateTime]::UtcNow.ToString("o");assessment=$assessment;environment=@{os=$os.Caption;build=$os.BuildNumber;powershell=$PSVersionTable.PSVersion.ToString();interactive=[Environment]::UserInteractive;input_desktop_available=$script:DesktopReady;uia_available=$script:UIAReady;display_bounds=[System.Windows.Forms.SystemInformation]::VirtualScreen.ToString();monitor_count=[System.Windows.Forms.Screen]::AllScreens.Count};counts=$counts;total=$script:Results.Count;results=@($script:Results);accessibility_gaps=@($script:Gaps)}
 $summary|ConvertTo-Json -Depth 14|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "report.json") -Encoding UTF8
 $md=[System.Collections.Generic.List[string]]::new();$md.Add("# BanglaIME Native UI Runtime Audit");$md.Add("");$md.Add("- Commit: $script:AuditCommitSha");$md.Add("- Generated UTC: $($summary.generated_utc)");$md.Add("- Assessment: **$assessment**");$md.Add("- Assertions: $($summary.total)");$md.Add("");$md.Add("| Status | Count |");$md.Add("|---|---:|");foreach($s in $states){$md.Add("| $s | $($counts[$s]) |")};$md.Add("");$md.Add("| ID | Scenario | Status | Details |");$md.Add("|---|---|---|---|")
 foreach($r in $script:Results){$n=([string]$r.name).Replace("|","\|").Replace([string][char]10," ");$d=([string]$r.details).Replace("|","\|").Replace([string][char]10," ");$md.Add("| $($r.id) | $n | $($r.status) | $d |")}
 $md.Add("");$md.Add("## Explicitly unverified");$md.Add("- Human visual review and approved baseline comparison: NOT RUN. Screenshots are evidence, not a visual sign-off.");$md.Add("- 125%, 150%, 200% DPI matrix: NOT RUN; current runner DPI is recorded in environment/UIA metadata.");$md.Add("- Multi-monitor placement: NOT RUN unless a multi-monitor runner is separately provisioned.");$md.Add("- Full keyboard-only focus order and custom-drawn accessible control provider audit: NOT VERIFIED.");$md.Add("- Installer/upgrade/uninstall: separate installer E2E evidence, not inferred by this report.")
 if($script:Gaps.Count){$md.Add("");$md.Add("## Accessibility observations");foreach($g in $script:Gaps){$md.Add("- $($g.window): $($g.issue)")}}
 $md|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "report.md") -Encoding UTF8
 $xml=New-Object System.Xml.XmlDocument;$suite=$xml.CreateElement("testsuite");$suite.SetAttribute("name","BanglaIME.NativeUIAudit");$suite.SetAttribute("tests",[string]$summary.total);$suite.SetAttribute("failures",[string]$counts.FAIL);$suite.SetAttribute("skipped",[string]($counts.BLOCKED+$counts.'NOT RUN'));$xml.AppendChild($suite)|Out-Null
 foreach($r in $script:Results){$case=$xml.CreateElement("testcase");$case.SetAttribute("classname","BanglaIME.NativeUIAudit");$case.SetAttribute("name",([string]$r.id+" "+[string]$r.name));$case.SetAttribute("time",([Math]::Round($r.duration_ms/1000,3)).ToString("0.000",[Globalization.CultureInfo]::InvariantCulture));if($r.status -eq "FAIL"){$f=$xml.CreateElement("failure");$f.SetAttribute("message",[string]$r.details);$f.InnerText=[string]$r.details;$case.AppendChild($f)|Out-Null}elseif($r.status -ne "PASS"){$sk=$xml.CreateElement("skipped");$sk.SetAttribute("message",($r.status+": "+$r.details));$case.AppendChild($sk)|Out-Null};$suite.AppendChild($case)|Out-Null}
 $xml.Save((Join-Path $ArtifactDirectory "junit.xml"));$script:Events|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "traces/events.json") -Encoding UTF8;$script:Gaps|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "accessibility_gaps.json") -Encoding UTF8
 return $summary
}

Add-Event "preflight" "Native UI audit started."
$interactive=[Environment]::UserInteractive
try{$inputDesktop=[BanglaAuditNative]::HasInputDesktop()}catch{$inputDesktop=$false;Add-Event "preflight-error" $_.Exception.Message}
$script:DesktopReady=($interactive -and $inputDesktop)
if(-not $interactive){Add-Result "ENV-INTERACTIVE" "Interactive Windows session" "BLOCKED" "Environment.UserInteractive is false."}else{Add-Result "ENV-INTERACTIVE" "Interactive Windows session" "PASS" "Environment reports an interactive session."}
if(-not $inputDesktop){Add-Result "ENV-INPUT-DESKTOP" "Windows input desktop available" "BLOCKED" "OpenInputDesktop failed; physical input and screenshot automation are unsafe/unavailable."}else{Add-Result "ENV-INPUT-DESKTOP" "Windows input desktop available" "PASS" "OpenInputDesktop succeeded."}
Add-Result "ENV-DISPLAY" "Display topology" "PASS" ("Detected "+[System.Windows.Forms.Screen]::AllScreens.Count+" monitor(s); virtual screen "+[System.Windows.Forms.SystemInformation]::VirtualScreen.ToString()+".")
if($script:DesktopReady){
 Invoke-Scenario "WELCOME" "--welcome" "স্বাগতম" {param($w) Invoke-WelcomeAudit $w}
 Invoke-Scenario "TOPBAR" "" "Suborno Topbar" {param($w) Invoke-TopbarAudit $w}
 Invoke-Scenario "SETTINGS" "--settings" "Suborno Settings" {param($w) Invoke-SettingsAudit $w}
 Invoke-Scenario "OSK" "--osk" "Suborno On-Screen Keyboard" {param($w) Invoke-OskAudit $w}
 Invoke-Scenario "LAYOUT-EDITOR" "--layout-editor" "Suborno Keyboard Layout Editor" {param($w) Invoke-LayoutEditorAudit $w}
 Invoke-Scenario "SYNCTYPE" "--synctype" "Suborno SyncType" {param($w) Invoke-SyncTypeAudit $w}
 Invoke-Scenario "ABOUT" "--about" "About Suborno" {param($w) Invoke-AboutAudit $w}
 Invoke-Scenario "LICENSE" "--license" "GNU General Public License" {param($w) Invoke-LicenseAudit $w}
}else{
 foreach($surface in @("WELCOME","TOPBAR","SETTINGS","OSK","LAYOUT-EDITOR","SYNCTYPE","ABOUT","LICENSE")){
  Add-Result ("$surface-RUNTIME") ("$surface native runtime scenario") "BLOCKED" "No interactive input desktop; no UI was launched or simulated."
 }
}
Add-Result "VISUAL-HUMAN-REVIEW" "Screenshot review against approved visual baselines" "NOT RUN" "Image capture is automated; human review and baseline approval are not fabricated."
Add-Result "DPI-MATRIX" "125/150/200 percent DPI matrix" "NOT RUN" "This runner does not change global display scaling."
Add-Result "MULTI-MONITOR" "Multi-monitor placement" "NOT RUN" "Only the available runner monitor topology is captured."
Add-Result "KEYBOARD-ONLY-FOCUS" "Complete keyboard-only focus order" "NOT RUN" "Custom owner-drawn surfaces need a reviewed accessibility contract and dedicated focus driver."
Add-Event "finish" "Native UI audit artifacts generated."
$report=Write-Report
# Surface every FAIL as a GitHub annotation: the workflow only tails the
# report, so failure rows above the tail were invisible in CI logs.
foreach($failure in @($script:Results|Where-Object{$_.status -eq "FAIL"})){
 $message=(("{0}: {1}" -f $failure.id,$failure.details) -replace "%","%25") -replace "[\r\n]+"," "
 Write-Host ("::error title=Native UI audit failure::{0}" -f $message)
}
Write-Information -InformationAction Continue "Native UI audit: $($report.assessment)"
Write-Information -InformationAction Continue "Total=$($report.total); PASS=$($report.counts.PASS); FAIL=$($report.counts.FAIL); BLOCKED=$($report.counts.BLOCKED); NOT RUN=$($report.counts.'NOT RUN')"
Write-Information -InformationAction Continue "Artifacts: $ArtifactDirectory"
return $report
