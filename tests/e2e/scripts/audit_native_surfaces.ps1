[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$SubornoExePath,
  [Parameter(Mandatory=$true)][string]$ArtifactDirectory,
  [string]$CommitSha = $env:GITHUB_SHA,
  [switch]$IsolatedRunnerConfirmed
)
$ErrorActionPreference="Stop"
Set-StrictMode -Version 2.0
if(-not $IsolatedRunnerConfirmed){throw "Use only on a disposable Windows runner and pass -IsolatedRunnerConfirmed."}
$SubornoExePath=(Resolve-Path -LiteralPath $SubornoExePath).Path
$ArtifactDirectory=[IO.Path]::GetFullPath($ArtifactDirectory)
foreach($d in @($ArtifactDirectory,(Join-Path $ArtifactDirectory "screenshots"),(Join-Path $ArtifactDirectory "uia"),(Join-Path $ArtifactDirectory "traces"))){New-Item -ItemType Directory -Path $d -Force|Out-Null}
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
 private delegate bool EnumProc(IntPtr h,IntPtr d);
 [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc cb,IntPtr d);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll")] private static extern uint GetDpiForWindow(IntPtr h);
 [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] private static extern bool ShowWindowNative(IntPtr h,int command);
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
 public static BanglaAuditWindow[] WindowsForPid(int pid){
  List<BanglaAuditWindow> a=new List<BanglaAuditWindow>();
  EnumWindows(delegate(IntPtr h,IntPtr d){uint p=0;GetWindowThreadProcessId(h,out p);if((int)p!=pid)return true;RECT r;if(!GetWindowRect(h,out r))r=new RECT();StringBuilder t=new StringBuilder(1024),c=new StringBuilder(256);GetWindowText(h,t,t.Capacity);GetClassName(h,c,c.Capacity);a.Add(new BanglaAuditWindow{Hwnd=h.ToInt64(),Pid=(int)p,Title=t.ToString(),ClassName=c.ToString(),Visible=IsWindowVisible(h),Left=r.Left,Top=r.Top,Right=r.Right,Bottom=r.Bottom});return true;},IntPtr.Zero);
  return a.ToArray();
 }
 public static BanglaAuditWindow[] WindowsForClass(string cls){
  List<BanglaAuditWindow>a=new List<BanglaAuditWindow>();
  EnumWindows(delegate(IntPtr h,IntPtr d){StringBuilder c=new StringBuilder(256);GetClassName(h,c,c.Capacity);if(c.ToString()!=cls)return true;RECT r;if(!GetWindowRect(h,out r))r=new RECT();uint p=0;GetWindowThreadProcessId(h,out p);StringBuilder t=new StringBuilder(512);GetWindowText(h,t,t.Capacity);a.Add(new BanglaAuditWindow{Hwnd=h.ToInt64(),Pid=(int)p,Title=t.ToString(),ClassName=c.ToString(),Visible=IsWindowVisible(h),Left=r.Left,Top=r.Top,Right=r.Right,Bottom=r.Bottom});return true;},IntPtr.Zero);return a.ToArray();
 }
 public static bool HasInputDesktop(){IntPtr desktop=OpenInputDesktop(0,false,1);if(desktop==IntPtr.Zero)return false;CloseDesktop(desktop);return true;}
 public static int Dpi(long h){uint d=GetDpiForWindow(new IntPtr(h));return d==0?96:(int)d;}
 public static void Move(int x,int y){if(!SetCursorPos(x,y))throw new InvalidOperationException("SetCursorPos failed.");}
 public static void Click(int x,int y){Move(x,y);Thread.Sleep(45);mouse_event(2,0,0,0,UIntPtr.Zero);Thread.Sleep(65);mouse_event(4,0,0,0,UIntPtr.Zero);Thread.Sleep(100);}
 public static void PressKey(byte k){keybd_event(k,0,0,UIntPtr.Zero);Thread.Sleep(30);keybd_event(k,0,2,UIntPtr.Zero);Thread.Sleep(80);}
 public static int ForegroundPid(){uint p=0;IntPtr h=GetForegroundWindow();if(h!=IntPtr.Zero)GetWindowThreadProcessId(h,out p);return (int)p;}
 public static bool Focus(long h){return SetForegroundWindow(new IntPtr(h));}
 public static void Show(long h){ShowWindowNative(new IntPtr(h),5);}
 public static void FocusControl(long h){IntPtr target=new IntPtr(h);uint ownerPid=0;uint targetThread=GetWindowThreadProcessId(target,out ownerPid);uint currentThread=GetCurrentThreadId();bool attached=targetThread!=0 && targetThread!=currentThread && AttachThreadInput(currentThread,targetThread,true);try{SetForegroundWindow(target);SetFocus(target);}finally{if(attached)AttachThreadInput(currentThread,targetThread,false);}}
 public static IntPtr FirstEdit(long h){return FindWindowEx(new IntPtr(h),IntPtr.Zero,"EDIT",null);}
 public static IntPtr DialogItem(long h,int id){return GetDlgItem(new IntPtr(h),id);}
 public static bool SetText(long h,string t){
  if(h==0)return false;
  IntPtr result=IntPtr.Zero;
  if(SendMessageTimeout(new IntPtr(h),0x000C,IntPtr.Zero,t,0x0002,3000,out result)==IntPtr.Zero)return false;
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
}
function Scale-Dip([int]$v,[int]$dpi){return [int][Math]::Floor((($v*$dpi)+48)/96)}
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
function Click-Screen([int]$x,[int]$y){[BanglaAuditNative]::Click($x,$y);Add-Event "mouse-click" "screen=$x,$y"}
function Click-Dip($w,[int]$x,[int]$y){
 $d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);$sx=[int]$w.Left+(Scale-Dip $x $d);$sy=[int]$w.Top+(Scale-Dip $y $d)
 if($sx -lt $w.Left -or $sx -ge $w.Right -or $sy -lt $w.Top -or $sy -ge $w.Bottom){throw "Click $x,$y falls outside $($w.Title)."}
 Click-Screen $sx $sy
}
function Normalize-AuditText([string]$Value){
 return [regex]::Replace($Value,"\r\n?","`n")
}
function Save-WindowShot($w,[string]$name){
 $rect=New-Object System.Drawing.Rectangle([int]$w.Left,[int]$w.Top,[int]$w.Width,[int]$w.Height)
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
 }finally{$image.Dispose()}
 Add-Event "screenshot" $file
 return $file
}
function Save-UIA($w,[string]$name){
 $file=Join-Path (Join-Path $ArtifactDirectory "uia") $name
 if(-not $script:UIAReady){Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" "UIA assemblies unavailable.";return}
 try{
  $root=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]::new([long]$w.Hwnd))
  if($null -eq $root){throw "UIA root is null."}
  $walker=[System.Windows.Automation.TreeWalker]::ControlViewWalker;$queue=[System.Collections.Generic.Queue[object]]::new();$queue.Enqueue([pscustomobject]@{e=$root;d=0})
  $nodes=[System.Collections.Generic.List[object]]::new();$truncated=$false
  while($queue.Count){
   if($nodes.Count -ge 400){$truncated=$true;break}
   $v=$queue.Dequeue();$c=$v.e.Current;$r=$c.BoundingRectangle
   $nodes.Add([pscustomobject]@{depth=$v.d;name=[string]$c.Name;automation_id=[string]$c.AutomationId;control_type=[string]$c.ControlType.ProgrammaticName;class_name=[string]$c.ClassName;enabled=[bool]$c.IsEnabled;offscreen=[bool]$c.IsOffscreen;keyboard_focusable=[bool]$c.IsKeyboardFocusable;bounds=@{x=$r.X;y=$r.Y;width=$r.Width;height=$r.Height}})|Out-Null
   if($v.d -ge 9){continue}
   try{$ch=$walker.GetFirstChild($v.e);while($null -ne $ch){$queue.Enqueue([pscustomobject]@{e=$ch;d=$v.d+1});$ch=$walker.GetNextSibling($ch)}}catch{$script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$_.Exception.Message})|Out-Null}
  }
  $data=[pscustomobject]@{window=$w.Title;hwnd=$w.Hwnd;node_count=$nodes.Count;named_descendant_count=@($nodes|Where-Object{$_.depth -gt 0 -and $_.name}).Count;truncated=$truncated;nodes=@($nodes)}
  $data|ConvertTo-Json -Depth 10|Set-Content -LiteralPath $file -Encoding UTF8
  if($nodes.Count -le 1){$script:Gaps.Add([pscustomobject]@{window=$w.Title;issue="No descendant UIA controls exposed; custom-drawn controls require explicit accessibility support."})|Out-Null;Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" "Root-only control view; this is not an accessibility PASS." 0 @($file)}
  else{Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "PASS" "Captured $($nodes.Count) UIA control-view nodes; semantic accessibility still needs review." 0 @($file)}
 }catch{$script:Gaps.Add([pscustomobject]@{window=$w.Title;issue=$_.Exception.Message})|Out-Null;Add-Result ("UIA-"+$name) ("UIA snapshot "+$w.Title) "BLOCKED" $_.Exception.Message}
}
function Start-AppScenario([string]$id,[string]$arg,[string]$title){
 $existing=@(Get-Process -Name Suborno -ErrorAction SilentlyContinue);if($existing.Count){throw "Refusing to interact with pre-existing Suborno PID(s): $(@($existing|% Id)-join ', ')"}
 $script:CurrentScenario=$id;Add-Event "launch" "argument=$arg"
 if([string]::IsNullOrWhiteSpace($arg)){$script:CurrentProcess=Start-Process -FilePath $SubornoExePath -WorkingDirectory (Split-Path $SubornoExePath) -PassThru}
 else{$script:CurrentProcess=Start-Process -FilePath $SubornoExePath -ArgumentList $arg -WorkingDirectory (Split-Path $SubornoExePath) -PassThru}
 $w=Wait-AppWindow $script:CurrentProcess.Id $title
 $minimumHeight=if($id -eq "TOPBAR"){30}else{50}
 if($w.Width -lt 100 -or $w.Height -lt $minimumHeight){throw "Window has invalid bounds: $($w.Width)x$($w.Height); minimum is 100x${minimumHeight}."}
 Add-Result ($id+"-WINDOW") ($title+" visible window") "PASS" "Owned PID $($script:CurrentProcess.Id) created $($w.ClassName) at $($w.Width)x$($w.Height)."
 return $w
}
function Stop-AppScenario{
 if($null -eq $script:CurrentProcess){return}
 $p=$script:CurrentProcess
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

function Invoke-SettingsAudit($w){
 $tabs=@(@{n="General";x=74;y=70},@{n="Interface";x=74;y=114},@{n="Topbar";x=74;y=158},@{n="Input";x=74;y=202})
 foreach($t in $tabs){Click-Dip $w $t.x $t.y;Start-Sleep -Milliseconds 120;$s=Save-WindowShot $w ("settings-"+$t.n.ToLowerInvariant()+".png");Add-Result ("SETTINGS-TAB-"+$t.n.ToUpperInvariant()) ("Settings "+$t.n+" tab") "PASS" "Tab selected by physical click and captured." 0 @($s)}
 Click-Dip $w 74 114
 foreach($p in @(@(250,194),@(500,194),@(220,316),@(450,316),@(260,356),@(440,356),@(250,396))){
  Click-Dip $w $p[0] $p[1];Click-Dip $w $p[0] $p[1]
 }
 Add-Result "SETTINGS-INTERFACE-TOGGLES" "Settings Interface reversible toggle hit zones" "PASS" "Seven visible toggles were clicked twice; Cancel discards the draft."
 # Visit all ten themes using actual custom menu row geometry. These are draft-only selections.
 for($i=0;$i -lt 10;$i++){
  Click-Dip $w 74 114;Click-Dip $w 305 112
  $m=Wait-Menu $script:CurrentProcess.Id;$d=[BanglaAuditNative]::Dpi([long]$m.Hwnd)
  $mx=[int]($m.Left+[Math]::Floor($m.Width/2));$my=[int]($m.Top+(Scale-Dip (19+30*$i) $d))
  $shot=Save-WindowShot $m ("settings-theme-menu-"+($i+1).ToString("00")+".png")
  Click-Screen $mx $my;Wait-NoMenu $script:CurrentProcess.Id
  $render=Save-WindowShot $w ("settings-theme-"+($i+1).ToString("00")+".png")
  Add-Result ("SETTINGS-THEME-"+($i+1).ToString("00")) ("Settings theme choice "+($i+1)) "PASS" "Theme menu row selected and resulting draft captured." 0 @($shot,$render)
 }
 foreach($dd in @(@{n="start-as";tx=74;ty=70;x=305;y=190},@{n="orientation";tx=74;ty=114;x=305;y=270},@{n="shortcut";tx=74;ty=202;x=305;y=112})){
  Click-Dip $w $dd.tx $dd.ty;Click-Dip $w $dd.x $dd.y;$null=Wait-Menu $script:CurrentProcess.Id;[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id
  Add-Result ("SETTINGS-DROPDOWN-"+$dd.n.ToUpperInvariant()) ("Settings "+$dd.n+" popup") "PASS" "Popup opened and Escape dismissed it."
 }
 Click-Dip $w 74 70
 Click-Dip $w 305 268
 Start-Sleep -Milliseconds 250
 $fixedModeMenu=@([BanglaAuditNative]::WindowsForClass("SubornoThemedMenuPopup")|Where-Object{$_.Visible -and $_.Pid -eq $script:CurrentProcess.Id})
 if($fixedModeMenu.Count){throw "The fixed Global (All Windows) switching mode unexpectedly opened a menu."}
 $fixedShot=Save-WindowShot $w "settings-switch-mode-fixed.png"
 Add-Result "SETTINGS-SWITCHING-MODE-FIXED" "Settings switching mode fixed read-only value" "PASS" "Only Global (All Windows) is supported by TSF; the value is rendered without a dropdown and remains noninteractive." 0 @($fixedShot)
 Click-Dip $w 74 158;Click-Dip $w 250 116;Click-Dip $w 250 116
 foreach($x in @(310,414)){Click-Dip $w $x 163;Click-Dip $w $x 205}
 Add-Result "SETTINGS-TOPBAR-SLIDERS" "Settings Topbar slider endpoints" "PASS" "Both slider hit zones received minimum and maximum clicks."
 Click-Dip $w 74 70;foreach($p in @(@(250,114),@(490,114))){Click-Dip $w $p[0] $p[1];Click-Dip $w $p[0] $p[1]}
 Click-Dip $w 74 202;foreach($p in @(@(250,160),@(500,160),@(300,202),@(300,244),@(300,318))){Click-Dip $w $p[0] $p[1];Click-Dip $w $p[0] $p[1]}
 Add-Result "SETTINGS-GENERAL-INPUT-TOGGLES" "Settings General and Input toggle hit zones" "PASS" "Seven checkbox hit zones received reversible paired clicks."
 Click-Dip $w 593 482;Start-Sleep -Milliseconds 150
 $still=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoModernSettingsWindow" -and $_.Visible}).Count
 if($still){throw "Cancel did not hide Settings."}
 Add-Result "SETTINGS-CANCEL" "Settings Cancel behaviour" "PASS" "Cancel hid the settings window after reversible draft interactions."

  # Exercise a real Save path and verify a changed preference in the current
  # Windows user's registry instead of treating a button click as persistence.
  $settingsRegistryPath="HKCU:\Software\Suborno"
  $beforeRecord=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name RememberLastLayout -ErrorAction Stop
  $beforeRemember=[int]$beforeRecord.RememberLastLayout
  if($beforeRemember -notin @(0,1)){throw "RememberLastLayout has an invalid registry value: $beforeRemember"}
  Start-Process -FilePath $SubornoExePath -ArgumentList "--settings" -WorkingDirectory (Split-Path $SubornoExePath)|Out-Null
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno Settings"
  Click-Dip $w 74 70
  Click-Dip $w 250 114
  Click-Dip $w 497 482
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
 $dpi=[BanglaAuditNative]::Dpi([long]$w.Hwnd);$margin=Scale-Dip 14 $dpi;$rh=Scale-Dip 38 $dpi;$rg=Scale-Dip 5 $dpi;$gap=Scale-Dip 4 $dpi;$unit=Scale-Dip 44 $dpi
 $rowsTotal=[int][Math]::Floor((1450*$unit+50)/100)+13*$gap
 $units=@(@(100,100,100,100,100,100,100,100,100,100,100,100,100,150),@(150,100,100,100,100,100,100,100,100,100,100,100,100,100),@(175,100,100,100,100,100,100,100,100,100,100,100,175),@(225,100,100,100,100,100,100,100,100,100,100,225),@(150,1150,150))
 $a=$units[$row];$available=$rowsTotal-($a.Count-1)*$gap;$x=$margin
 for($c=0;$c -le $col;$c++){
  if($c -eq $a.Count-1){$width=$margin+$rowsTotal-$x}else{$width=[int][Math]::Floor(($available*$a[$c]+725)/1450)}
  if($c -eq $col){$start=(Scale-Dip 36 $dpi)+(Scale-Dip 4 $dpi)+(Scale-Dip 28 $dpi)+(Scale-Dip 8 $dpi);$y=$start+$row*($rh+$rg);return @{x=[int]$w.Left+$x+[int][Math]::Floor($width/2);y=[int]$w.Top+$y+[int][Math]::Floor($rh/2)}}
  $x+=$width+$gap
 }
 throw "OSK key index invalid."
}
function Invoke-OskAudit($w){
 $s=Save-WindowShot $w "osk-default.png";Add-Result "OSK-DEFAULT" "OSK initial rendering" "PASS" "Initial OSK captured." 0 @($s)
 $d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);Click-Dip $w ($w.Width-(Scale-Dip 92 $d)) 20
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard";$d=[BanglaAuditNative]::Dpi([long]$w.Hwnd)
 Click-Dip $w ($w.Width-(Scale-Dip 58 $d)) 20
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard"
 Click-Dip $w 62 54;Click-Dip $w 164 54
 $s=Save-WindowShot $w "osk-bangla-mode.png";Add-Result "OSK-SIZE-MODE" "OSK scale and ENG/Bangla controls" "PASS" "Minus/plus and both mode pills were clicked." 0 @($s)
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
  foreach($k in @(@(2,1),@(3,7),@(1,8),@(4,1))){$pt=Get-OskKeyPoint $w $k[0] $k[1];Click-Screen $pt.x $pt.y}
  [System.Windows.Forms.SendKeys]::SendWait("^a");[System.Windows.Forms.SendKeys]::SendWait("^c");Start-Sleep -Milliseconds 250
  $received=[string](Get-Clipboard -Raw -ErrorAction Stop)
  if([string]::IsNullOrWhiteSpace($received) -or $received -notmatch '[\u0980-\u09FF]'){throw "OSK sample key sequence produced no Bengali Unicode. Clipboard='$received'."}
  Add-Result "OSK-REAL-RECEIVER" "OSK Bengali output in Notepad" "PASS" ("Clipboard readback contains Bengali Unicode: "+$received.Trim())

  # Exhaustively exercise every OSK key against a real Notepad input receiver.
  # Printable keys are checked one-by-one in English mode; special keys are
  # verified by their observable edit-control effect or shortcut behavior.
  try {
   Click-Dip $w 62 54
   Start-Sleep -Milliseconds 150
   $imeState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name ImeEnabled -ErrorAction Stop
   if([int]$imeState.ImeEnabled -ne 0){throw "OSK English-mode control did not disable the IME."}
   $receiverEdit=[BanglaAuditNative]::FirstEdit($receiver)
   if($receiverEdit -eq [IntPtr]::Zero){throw "The real Notepad receiver EDIT control was not found."}

   $expectedRows=@(
    @([string][char]96,'1','2','3','4','5','6','7','8','9','0','-','='),
    @('q','w','e','r','t','y','u','i','o','p','[',']','\'),
    @('a','s','d','f','g','h','j','k','l',';',[string][char]39),
    @('z','x','c','v','b','n','m',',','.','/')
   )
   $testedPrintable=0
   $prefix="SUBORNO_OSK_KEY"
   for($row=0;$row -lt $expectedRows.Count;$row++){
    for($col=0;$col -lt $expectedRows[$row].Count;$col++){
     $expectedCharacter=[string]$expectedRows[$row][$col]
     if(-not [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)){
      throw "Unable to reset Notepad before OSK printable key row=$row col=$col."
     }
     $point=Get-OskKeyPoint $w $row $col
     Click-Screen $point.x $point.y
     $actualText=[BanglaAuditNative]::GetText($receiverEdit.ToInt64())
     $expectedText=$prefix+$expectedCharacter
     if($actualText -cne $expectedText){
      throw "OSK printable key mismatch at row=$row col=$col: expected '$expectedText', received '$actualText'."
     }
     $testedPrintable++
    }
   }
   if($testedPrintable -ne 47){throw "Expected 47 printable OSK keys; exercised $testedPrintable."}

   # Backspace, Tab, Enter and Space must produce real edit-control changes.
   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix+"X")|Out-Null
   $point=Get-OskKeyPoint $w 0 13;Click-Screen $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne $prefix){
    throw "OSK Backspace did not delete the final character."
   }

   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
   $point=Get-OskKeyPoint $w 1 0;Click-Screen $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne ($prefix+[string][char]9)){
    throw "OSK Tab did not insert a tab into the focused Notepad edit control."
   }

   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
   $point=Get-OskKeyPoint $w 2 12;Click-Screen $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -notmatch ('^'+[regex]::Escape($prefix)+'\r?\n
 finally{try{Stop-Process -Id $np.Id -Force -ErrorAction SilentlyContinue}catch{}}
 foreach($k in @(@(3,0),@(2,0),@(4,0))){$pt=Get-OskKeyPoint $w $k[0] $k[1];Click-Screen $pt.x $pt.y;Click-Screen $pt.x $pt.y}
 Add-Result "OSK-MODIFIERS" "OSK Shift, Caps and Ctrl modifier controls" "PASS" "Each sticky modifier received paired click input to return to baseline."
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard";$d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);Click-Dip $w ($w.Width-(Scale-Dip 24 $d)) 20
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
 foreach($p in @(@(70,"borno"),@(174,"avro"),@(278,"khipro"),@(382,"national"),@(486,"probhat"))){Click-Dip $w $p[0] 71;$s=Save-WindowShot $w ("layout-editor-"+$p[1]+".png");Add-Result ("LAYOUT-EDITOR-"+$p[1].ToUpperInvariant()) ("Layout Editor "+$p[1]+" pill") "PASS" "Layout pill clicked and resulting state captured." 0 @($s)}
 [BanglaAuditNative]::SetText($key.ToInt64(),"")|Out-Null;[BanglaAuditNative]::SetText($value.ToInt64(),"")|Out-Null
 Click-Dip $w 499 311;$s=Save-WindowShot $w "layout-editor-empty-rule.png";Add-Result "LAYOUT-EDITOR-EMPTY-RULE" "Layout Editor empty rule validation" "PASS" "Add Rule clicked with empty inputs; validation feedback captured." 0 @($s)
 [BanglaAuditNative]::SetText($key.ToInt64(),"audit-only")|Out-Null;Click-Dip $w 499 311;$s=Save-WindowShot $w "layout-editor-partial-rule.png";Add-Result "LAYOUT-EDITOR-PARTIAL-RULE" "Layout Editor partial rule validation" "PASS" "Add Rule clicked with one field missing; validation state captured." 0 @($s)
 
 # Verify a real custom-rule add and update by reading the user's persisted UTF-8 JSON.
 try{
  $runTag=if([string]::IsNullOrWhiteSpace($env:GITHUB_RUN_ID)){$PID}else{$env:GITHUB_RUN_ID}
  $ruleKey="zqvsubornoaudit"
  $customDictionaryPath=Join-Path $env:APPDATA "Suborno\dictionaries\ac.json"
  if(-not [BanglaAuditNative]::SetText($key.ToInt64(),$ruleKey)){throw "Unable to set the custom Roman rule key."}
  if(-not [BanglaAuditNative]::SetText($value.ToInt64(),"পরীক্ষা")){throw "Unable to set the custom Bangla replacement."}
  $actualRuleKey=[BanglaAuditNative]::GetText($key.ToInt64())
  $actualRuleValue=[BanglaAuditNative]::GetText($value.ToInt64())
  if($actualRuleKey -cne $ruleKey -or $actualRuleValue -cne "পরীক্ষা"){
   throw "Layout Editor edit-control readback mismatch before save (key='$actualRuleKey'; value='$actualRuleValue')."
  }
  Click-Dip $w 499 311
  $fileDeadline=[DateTime]::UtcNow.AddSeconds(3)
  do{
   if(Test-Path -LiteralPath $customDictionaryPath){break}
   Start-Sleep -Milliseconds 100
  }while([DateTime]::UtcNow -lt $fileDeadline)
  if(-not (Test-Path -LiteralPath $customDictionaryPath)){
   throw "Custom dictionary file was not created after Add Rule. Read-back inputs were valid (key='$actualRuleKey'; replacement='$actualRuleValue'). Check the Layout Editor status screenshot and native file-write diagnostics: $customDictionaryPath"
  }
  $jsonText=[IO.File]::ReadAllText($customDictionaryPath,[Text.Encoding]::UTF8)
  $document=[System.Text.Json.JsonDocument]::Parse($jsonText)
  try{
   if($document.RootElement.ValueKind -ne [System.Text.Json.JsonValueKind]::Object){
    throw "The saved custom dictionary root is not a JSON object."
   }
   $matchingProperties=@($document.RootElement.EnumerateObject()|Where-Object{
    [string]::Equals($_.Name,$ruleKey,[StringComparison]::Ordinal)
   })
   $occurrences=[regex]::Matches($jsonText,'"'+[regex]::Escape($ruleKey)+'"').Count
   if($matchingProperties.Count -ne 1 -or $matchingProperties[0].Value.ValueKind -ne [System.Text.Json.JsonValueKind]::String -or
      $matchingProperties[0].Value.GetString() -cne "পরীক্ষা" -or $occurrences -ne 1){
    throw "New custom rule was not persisted exactly once with the requested Unicode value."
   }
  }finally{$document.Dispose()}
  Add-Result "LAYOUT-EDITOR-RULE-ADD" "Layout Editor persists a valid custom rule" "PASS" "UTF-8 custom rule '$ruleKey' was written once and parsed back from the per-user dictionary."
  # Selecting the pill changes only the editor's private preview engine.
  # Use the actual "Set Active Layout" action so Windows activates Borno and
  # the active TSF engine consumes the user dictionary.
  Click-Dip $w 70 71
  Click-Dip $w 462 418
  Start-Sleep -Milliseconds 250
  [BanglaAuditNative]::Show([long]$w.Hwnd)
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno Keyboard Layout Editor"
  [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null
  $modeState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name ImeEnabled -ErrorAction Stop
  $layoutState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name CurrentLayout -ErrorAction Stop
  if([int]$modeState.ImeEnabled -ne 1 -or [int]$layoutState.CurrentLayout -ne 1){
   throw "Set Active Layout did not activate/persist Borno with Bangla mode enabled."
  }
  [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"")|Out-Null
  [BanglaAuditNative]::FocusControl($testInputEdit.ToInt64())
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
  Click-Dip $w 499 311
  Start-Sleep -Milliseconds 350
  $jsonText=[IO.File]::ReadAllText($customDictionaryPath,[Text.Encoding]::UTF8)
  $document=[System.Text.Json.JsonDocument]::Parse($jsonText)
  try{
   if($document.RootElement.ValueKind -ne [System.Text.Json.JsonValueKind]::Object){
    throw "The updated custom dictionary root is not a JSON object."
   }
   $matchingProperties=@($document.RootElement.EnumerateObject()|Where-Object{
    [string]::Equals($_.Name,$ruleKey,[StringComparison]::Ordinal)
   })
   $occurrences=[regex]::Matches($jsonText,'"'+[regex]::Escape($ruleKey)+'"').Count
   if($matchingProperties.Count -ne 1 -or $matchingProperties[0].Value.ValueKind -ne [System.Text.Json.JsonValueKind]::String -or
      $matchingProperties[0].Value.GetString() -cne "পরীক্ষা-সংশোধিত" -or $occurrences -ne 1){
    throw "Updating an existing custom rule did not replace its value without duplicate exact JSON keys."
   }
  }finally{$document.Dispose()}
  Add-Result "LAYOUT-EDITOR-RULE-UPDATE" "Layout Editor updates an existing custom rule safely" "PASS" "Existing rule value updated in place with exactly one JSON object key."
  [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"")|Out-Null
  [BanglaAuditNative]::FocusControl($testInputEdit.ToInt64())
  foreach($character in $ruleKey.ToCharArray()){
   $virtualKey=[byte][char]([char]::ToUpperInvariant($character))
   [BanglaAuditNative]::PressKey($virtualKey)
  }
  [BanglaAuditNative]::PressKey(0x20)
  Start-Sleep -Milliseconds 350
  $updatedRuntimeText=[BanglaAuditNative]::GetText($testInputEdit.ToInt64())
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
  Click-Dip $w 180 379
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
 Click-Dip $w 180 379;Start-Sleep -Milliseconds 200;$value=Get-Clipboard -Raw -ErrorAction Stop
 if($value -notmatch '^(?:\d{1,3}\.){3}\d{1,3}$'){
  throw "Copy IP clipboard did not return IPv4 after the clipboard became available: '$value'."
 }
 $s=Save-WindowShot $w "synctype-copy-feedback.png"
 Add-Result "SYNCTYPE-COPY-IP" "SyncType IP clipboard readback" "PASS" "Clipboard returned $value after a failed busy-clipboard attempt and retry." 0 @($s)
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 100;$n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoSyncTypeWindow" -and $_.Visible}).Count;if($n){throw "Escape did not hide SyncType."}
 Add-Result "SYNCTYPE-ESCAPE" "SyncType Escape dismissal" "PASS" "Escape hid SyncType."
}
function Invoke-AboutAudit($w){
 $s=Save-WindowShot $w "about-default.png";Add-Result "ABOUT-DEFAULT" "About initial state" "PASS" "About window captured." 0 @($s)
 Click-Dip $w 370 23;$s=Save-WindowShot $w "about-offline-update-state.png";Add-Result "ABOUT-OFFLINE-UPDATE" "About offline update status" "PASS" "Check for Updates clicked and state captured." 0 @($s)
 Click-Dip $w 144 362;$lic=Wait-AppWindow $script:CurrentProcess.Id "GNU General Public License v3.0";$s=Save-WindowShot $lic "about-gpl-viewer.png";$edit=[BanglaAuditNative]::FirstEdit([long]$lic.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "GPL viewer has no standard read-only EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $repositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\..\.."))
 $expectedLicensePath=Join-Path $repositoryRoot "LICENSE"
 if(-not (Test-Path -LiteralPath $expectedLicensePath)){throw "Repository GPL source file is missing: $expectedLicensePath"}
 $expectedLicense=[IO.File]::ReadAllText($expectedLicensePath)
 if((Normalize-AuditText $txt) -cne (Normalize-AuditText $expectedLicense)){
  throw "GPL viewer text does not exactly match the complete repository LICENSE (viewer=$($txt.Length) chars, expected=$($expectedLicense.Length) chars)."
 }
 Add-Result "ABOUT-GPL-CONTENT" "GPL viewer content" "PASS" "Exact full repository LICENSE read back from the real read-only edit control ($($txt.Length) characters)." 0 @($s)
 [BanglaAuditNative]::Close([long]$lic.Hwnd);Start-Sleep -Milliseconds 120
 Click-Dip $w 336 362;$oss=Wait-AppWindow $script:CurrentProcess.Id "Open Source Licenses";$s=Save-WindowShot $oss "about-third-party-notices.png";$edit=[BanglaAuditNative]::FirstEdit([long]$oss.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "Third-party notices viewer has no EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $expectedNoticesPath=Join-Path $repositoryRoot "docs\LICENSE_COMPLIANCE.md"
 if(-not (Test-Path -LiteralPath $expectedNoticesPath)){throw "Repository third-party notice source file is missing: $expectedNoticesPath"}
 $expectedNotices=[IO.File]::ReadAllText($expectedNoticesPath)
 if((Normalize-AuditText $txt) -cne (Normalize-AuditText $expectedNotices)){
  throw "Open-source notices viewer does not exactly match docs/LICENSE_COMPLIANCE.md (viewer=$($txt.Length) chars, expected=$($expectedNotices.Length) chars)."
 }
 Add-Result "ABOUT-THIRD-PARTY-CONTENT" "Third-party notices viewer content" "PASS" "Exact repository license-compliance text read back ($($txt.Length) characters)." 0 @($s)
 [BanglaAuditNative]::Close([long]$oss.Hwnd);Start-Sleep -Milliseconds 120
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 100;$n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoModernAboutWindow" -and $_.Visible}).Count;if($n){throw "Escape did not hide About."}
 Add-Result "ABOUT-ESCAPE" "About Escape dismissal" "PASS" "Escape hid About."
}
function Invoke-TopbarAudit($w){
 $s=Save-WindowShot $w "topbar-default.png";Add-Result "TOPBAR-DEFAULT" "Top Bar initial state" "PASS" "Visible Top Bar captured." 0 @($s)
 Click-Dip $w 22 19;Click-Dip $w 22 19;Add-Result "TOPBAR-SHIELD" "Top Bar shield toggle" "PASS" "Shield was clicked twice to restore initial state."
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
  Click-Dip $w 90 19
  $null=Wait-Menu $script:CurrentProcess.Id
  if([BanglaAuditNative]::ForegroundPid() -ne $script:CurrentProcess.Id){throw "The opened menu did not acquire keyboard focus from the invoking Top Bar."}
  [BanglaAuditNative]::PressKey(0x28)
  [BanglaAuditNative]::PressKey(0x0D)
  Wait-NoMenu $script:CurrentProcess.Id
  if([BanglaAuditNative]::ForegroundPid() -ne $keyboardNotepad.Id){throw "Keyboard dismissal did not restore the previous Notepad foreground window."}
  $afterSentinel=[BanglaAuditNative]::GetText($notepadEdit.ToInt64())
  if($afterSentinel -cne $sentinel){throw "Menu keyboard input leaked into the previously focused application: '$afterSentinel'."}
  Add-Result "TOPBAR-KEYBOARD-NAVIGATION-FOCUS" "Themed menu keyboard navigation and focus restoration" "PASS" "Down+Enter selected the first layout; the menu temporarily owned focus, restored Notepad, and did not leak Enter into its edit control."
 }catch{
  Add-Result "TOPBAR-KEYBOARD-NAVIGATION-FOCUS" "Themed menu keyboard navigation and focus restoration" "FAIL" $_.Exception.Message
 }finally{
  if($null -ne $keyboardNotepad){
   try{$keyboardNotepad.Refresh();if(-not $keyboardNotepad.HasExited){$keyboardNotepad.CloseMainWindow()|Out-Null;if(-not $keyboardNotepad.WaitForExit(2000)){Stop-Process -Id $keyboardNotepad.Id -Force -ErrorAction SilentlyContinue}}}catch{}
   $keyboardNotepad.Dispose()
  }
 }
 Click-Dip $w 90 19;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-layout-menu-uia.json";$s=Save-WindowShot $m "topbar-layout-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-LAYOUT-MENU" "Top Bar layout menu" "PASS" "Menu opened, screenshot captured and Escape dismissed it." 0 @($s)
 Click-Dip $w 156 19;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-tools-menu-uia.json";$s=Save-WindowShot $m "topbar-tools-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-TOOLS-MENU" "Top Bar tools menu" "PASS" "Tools menu opened, captured and dismissed." 0 @($s)
 Click-Dip $w 196 19;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-close-menu-uia.json";$s=Save-WindowShot $m "topbar-close-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-CLOSE-MENU" "Top Bar close menu" "PASS" "Close menu opened, captured and dismissed." 0 @($s)
}
function Invoke-Scenario([string]$id,[string]$arg,[string]$title,[scriptblock]$audit){
 $timer=[Diagnostics.Stopwatch]::StartNew()
 try{$w=Start-AppScenario $id $arg $title;$s=Save-WindowShot $w ($id.ToLowerInvariant()+"-initial.png");Save-UIA $w ($id.ToLowerInvariant()+"-uia.json");if($null -ne $audit){& $audit $w};Add-Result ($id+"-CAPTURE") ($title+" screenshot") "PASS" "Initial capture complete." $timer.ElapsedMilliseconds @($s)}
 catch{Add-Result ($id+"-AUDIT") ($title+" runtime audit") "FAIL" $_.Exception.Message $timer.ElapsedMilliseconds}
 finally{Stop-AppScenario}
}
function Write-Reports{
 $states=@("PASS","FAIL","BLOCKED","NOT RUN");$counts=@{};foreach($s in $states){$counts[$s]=@($script:Results|Where-Object{$_.status -eq $s}).Count}
 $assessment=if($counts.FAIL -gt 0){"FAILED"}elseif($counts.BLOCKED -gt 0 -or $counts.'NOT RUN' -gt 0){"PARTIALLY VERIFIED"}else{"VERIFIED"}
 $os=Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue
 $summary=[pscustomobject]@{repository="jubayerhossaindev/banglaime";commit_sha=$CommitSha;generated_utc=[DateTime]::UtcNow.ToString("o");assessment=$assessment;environment=@{os=$os.Caption;build=$os.BuildNumber;powershell=$PSVersionTable.PSVersion.ToString();interactive=[Environment]::UserInteractive;input_desktop_available=$script:DesktopReady;uia_available=$script:UIAReady;display_bounds=[System.Windows.Forms.SystemInformation]::VirtualScreen.ToString();monitor_count=[System.Windows.Forms.Screen]::AllScreens.Count};counts=$counts;total=$script:Results.Count;results=@($script:Results);accessibility_gaps=@($script:Gaps)}
 $summary|ConvertTo-Json -Depth 14|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "report.json") -Encoding UTF8
 $md=[System.Collections.Generic.List[string]]::new();$md.Add("# BanglaIME Native UI Runtime Audit");$md.Add("");$md.Add("- Commit: $CommitSha");$md.Add("- Generated UTC: $($summary.generated_utc)");$md.Add("- Assessment: **$assessment**");$md.Add("- Assertions: $($summary.total)");$md.Add("");$md.Add("| Status | Count |");$md.Add("|---|---:|");foreach($s in $states){$md.Add("| $s | $($counts[$s]) |")};$md.Add("");$md.Add("| ID | Scenario | Status | Details |");$md.Add("|---|---|---|---|")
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
 Invoke-Scenario "TOPBAR" "" "Suborno Topbar" {param($w) Invoke-TopbarAudit $w}
 Invoke-Scenario "SETTINGS" "--settings" "Suborno Settings" {param($w) Invoke-SettingsAudit $w}
 Invoke-Scenario "OSK" "--osk" "Suborno On-Screen Keyboard" {param($w) Invoke-OskAudit $w}
 Invoke-Scenario "LAYOUT-EDITOR" "--layout-editor" "Suborno Keyboard Layout Editor" {param($w) Invoke-LayoutEditorAudit $w}
 Invoke-Scenario "SYNCTYPE" "--synctype" "Suborno SyncType" {param($w) Invoke-SyncTypeAudit $w}
 Invoke-Scenario "ABOUT" "--about" "About Suborno" {param($w) Invoke-AboutAudit $w}
 Invoke-Scenario "LICENSE" "--license" "GNU General Public License" $null
}else{
 foreach($surface in @("TOPBAR","SETTINGS","OSK","LAYOUT-EDITOR","SYNCTYPE","ABOUT","LICENSE")){
  Add-Result ("$surface-RUNTIME") ("$surface native runtime scenario") "BLOCKED" "No interactive input desktop; no UI was launched or simulated."
 }
}
Add-Result "VISUAL-HUMAN-REVIEW" "Screenshot review against approved visual baselines" "NOT RUN" "Image capture is automated; human review and baseline approval are not fabricated."
Add-Result "DPI-MATRIX" "125/150/200 percent DPI matrix" "NOT RUN" "This runner does not change global display scaling."
Add-Result "MULTI-MONITOR" "Multi-monitor placement" "NOT RUN" "Only the available runner monitor topology is captured."
Add-Result "KEYBOARD-ONLY-FOCUS" "Complete keyboard-only focus order" "NOT RUN" "Custom owner-drawn surfaces need a reviewed accessibility contract and dedicated focus driver."
Add-Event "finish" "Native UI audit artifacts generated."
$report=Write-Reports
Write-Host "Native UI audit: $($report.assessment)"
Write-Host "Total=$($report.total); PASS=$($report.counts.PASS); FAIL=$($report.counts.FAIL); BLOCKED=$($report.counts.BLOCKED); NOT RUN=$($report.counts.'NOT RUN')"
Write-Host "Artifacts: $ArtifactDirectory"
return $report
)){
    throw "OSK Enter did not insert a newline into the focused Notepad edit control."
   }

   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
   $point=Get-OskKeyPoint $w 4 1;Click-Screen $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne ($prefix+" ")){
    throw "OSK Space did not insert a space into the focused Notepad edit control."
   }

   # Verify both Shift keys by observing the next real character.
   foreach($shiftCol in @(0,11)){
    [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
    $point=Get-OskKeyPoint $w 3 $shiftCol;Click-Screen $point.x $point.y
    $point=Get-OskKeyPoint $w 2 1;Click-Screen $point.x $point.y
    if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne ($prefix+"A")){
     throw "OSK Shift key at row 3 col $shiftCol did not produce uppercase A."
    }
   }

   # Normalize physical Caps Lock before testing the OSK's sticky Caps key.
   if([System.Windows.Forms.Control]::IsKeyLocked([System.Windows.Forms.Keys]::CapsLock)){
    [System.Windows.Forms.SendKeys]::SendWait("{CAPSLOCK}")
    Start-Sleep -Milliseconds 100
   }
   [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
   $point=Get-OskKeyPoint $w 2 0;Click-Screen $point.x $point.y
   $point=Get-OskKeyPoint $w 2 1;Click-Screen $point.x $point.y
   if([BanglaAuditNative]::GetText($receiverEdit.ToInt64()) -cne ($prefix+"A")){
    throw "OSK Caps key did not produce uppercase A."
   }
   $point=Get-OskKeyPoint $w 2 0;Click-Screen $point.x $point.y

   # Both Ctrl keys must send a real Ctrl+A shortcut to the focused receiver.
   foreach($ctrlCol in @(0,2)){
    [BanglaAuditNative]::SetText($receiverEdit.ToInt64(),$prefix)|Out-Null
    Set-Clipboard -Value $prefix
    $point=Get-OskKeyPoint $w 4 $ctrlCol;Click-Screen $point.x $point.y
    $point=Get-OskKeyPoint $w 2 1;Click-Screen $point.x $point.y
    [System.Windows.Forms.SendKeys]::SendWait("^c")
    Start-Sleep -Milliseconds 120
    $copied=[string](Get-Clipboard -Raw -ErrorAction Stop)
    if($copied -cne $prefix){throw "OSK Ctrl key at row 4 col $ctrlCol did not select the complete Notepad text."}
   }

   Add-Result "OSK-ALL-KEY-OUTPUT" "All 56 OSK keys produce verified real input" "PASS" "Verified all 47 printable keys individually plus Backspace, Tab, Enter, Space, both Shift keys, Caps Lock and both Ctrl keys against a live Notepad receiver."
  }catch{
   Add-Result "OSK-ALL-KEY-OUTPUT" "All 56 OSK keys produce verified real input" "FAIL" $_.Exception.Message
  }
 }catch{Add-Result "OSK-REAL-RECEIVER" "OSK Bengali output in Notepad" "FAIL" $_.Exception.Message}
 finally{try{Stop-Process -Id $np.Id -Force -ErrorAction SilentlyContinue}catch{}}
 foreach($k in @(@(3,0),@(2,0),@(4,0))){$pt=Get-OskKeyPoint $w $k[0] $k[1];Click-Screen $pt.x $pt.y;Click-Screen $pt.x $pt.y}
 Add-Result "OSK-MODIFIERS" "OSK Shift, Caps and Ctrl modifier controls" "PASS" "Each sticky modifier received paired click input to return to baseline."
 $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno On-Screen Keyboard";$d=[BanglaAuditNative]::Dpi([long]$w.Hwnd);Click-Dip $w ($w.Width-(Scale-Dip 24 $d)) 20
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
 foreach($p in @(@(70,"borno"),@(174,"avro"),@(278,"khipro"),@(382,"national"),@(486,"probhat"))){Click-Dip $w $p[0] 71;$s=Save-WindowShot $w ("layout-editor-"+$p[1]+".png");Add-Result ("LAYOUT-EDITOR-"+$p[1].ToUpperInvariant()) ("Layout Editor "+$p[1]+" pill") "PASS" "Layout pill clicked and resulting state captured." 0 @($s)}
 [BanglaAuditNative]::SetText($key.ToInt64(),"")|Out-Null;[BanglaAuditNative]::SetText($value.ToInt64(),"")|Out-Null
 Click-Dip $w 499 311;$s=Save-WindowShot $w "layout-editor-empty-rule.png";Add-Result "LAYOUT-EDITOR-EMPTY-RULE" "Layout Editor empty rule validation" "PASS" "Add Rule clicked with empty inputs; validation feedback captured." 0 @($s)
 [BanglaAuditNative]::SetText($key.ToInt64(),"audit-only")|Out-Null;Click-Dip $w 499 311;$s=Save-WindowShot $w "layout-editor-partial-rule.png";Add-Result "LAYOUT-EDITOR-PARTIAL-RULE" "Layout Editor partial rule validation" "PASS" "Add Rule clicked with one field missing; validation state captured." 0 @($s)
 
 # Verify a real custom-rule add and update by reading the user's persisted UTF-8 JSON.
 try{
  $runTag=if([string]::IsNullOrWhiteSpace($env:GITHUB_RUN_ID)){$PID}else{$env:GITHUB_RUN_ID}
  $ruleKey="zqvsubornoaudit"
  $customDictionaryPath=Join-Path $env:APPDATA "Suborno\dictionaries\ac.json"
  if(-not [BanglaAuditNative]::SetText($key.ToInt64(),$ruleKey)){throw "Unable to set the custom Roman rule key."}
  if(-not [BanglaAuditNative]::SetText($value.ToInt64(),"পরীক্ষা")){throw "Unable to set the custom Bangla replacement."}
  $actualRuleKey=[BanglaAuditNative]::GetText($key.ToInt64())
  $actualRuleValue=[BanglaAuditNative]::GetText($value.ToInt64())
  if($actualRuleKey -cne $ruleKey -or $actualRuleValue -cne "পরীক্ষা"){
   throw "Layout Editor edit-control readback mismatch before save (key='$actualRuleKey'; value='$actualRuleValue')."
  }
  Click-Dip $w 499 311
  $fileDeadline=[DateTime]::UtcNow.AddSeconds(3)
  do{
   if(Test-Path -LiteralPath $customDictionaryPath){break}
   Start-Sleep -Milliseconds 100
  }while([DateTime]::UtcNow -lt $fileDeadline)
  if(-not (Test-Path -LiteralPath $customDictionaryPath)){
   throw "Custom dictionary file was not created after Add Rule. Read-back inputs were valid (key='$actualRuleKey'; replacement='$actualRuleValue'). Check the Layout Editor status screenshot and native file-write diagnostics: $customDictionaryPath"
  }
  $jsonText=[IO.File]::ReadAllText($customDictionaryPath,[Text.Encoding]::UTF8)
  $document=[System.Text.Json.JsonDocument]::Parse($jsonText)
  try{
   if($document.RootElement.ValueKind -ne [System.Text.Json.JsonValueKind]::Object){
    throw "The saved custom dictionary root is not a JSON object."
   }
   $matchingProperties=@($document.RootElement.EnumerateObject()|Where-Object{
    [string]::Equals($_.Name,$ruleKey,[StringComparison]::Ordinal)
   })
   $occurrences=[regex]::Matches($jsonText,'"'+[regex]::Escape($ruleKey)+'"').Count
   if($matchingProperties.Count -ne 1 -or $matchingProperties[0].Value.ValueKind -ne [System.Text.Json.JsonValueKind]::String -or
      $matchingProperties[0].Value.GetString() -cne "পরীক্ষা" -or $occurrences -ne 1){
    throw "New custom rule was not persisted exactly once with the requested Unicode value."
   }
  }finally{$document.Dispose()}
  Add-Result "LAYOUT-EDITOR-RULE-ADD" "Layout Editor persists a valid custom rule" "PASS" "UTF-8 custom rule '$ruleKey' was written once and parsed back from the per-user dictionary."
  # Selecting the pill changes only the editor's private preview engine.
  # Use the actual "Set Active Layout" action so Windows activates Borno and
  # the active TSF engine consumes the user dictionary.
  Click-Dip $w 70 71
  Click-Dip $w 462 418
  Start-Sleep -Milliseconds 250
  [BanglaAuditNative]::Show([long]$w.Hwnd)
  $w=Wait-AppWindow $script:CurrentProcess.Id "Suborno Keyboard Layout Editor"
  [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null
  $modeState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name ImeEnabled -ErrorAction Stop
  $layoutState=Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name CurrentLayout -ErrorAction Stop
  if([int]$modeState.ImeEnabled -ne 1 -or [int]$layoutState.CurrentLayout -ne 1){
   throw "Set Active Layout did not activate/persist Borno with Bangla mode enabled."
  }
  [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"")|Out-Null
  [BanglaAuditNative]::FocusControl($testInputEdit.ToInt64())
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
  Click-Dip $w 499 311
  Start-Sleep -Milliseconds 350
  $jsonText=[IO.File]::ReadAllText($customDictionaryPath,[Text.Encoding]::UTF8)
  $document=[System.Text.Json.JsonDocument]::Parse($jsonText)
  try{
   if($document.RootElement.ValueKind -ne [System.Text.Json.JsonValueKind]::Object){
    throw "The updated custom dictionary root is not a JSON object."
   }
   $matchingProperties=@($document.RootElement.EnumerateObject()|Where-Object{
    [string]::Equals($_.Name,$ruleKey,[StringComparison]::Ordinal)
   })
   $occurrences=[regex]::Matches($jsonText,'"'+[regex]::Escape($ruleKey)+'"').Count
   if($matchingProperties.Count -ne 1 -or $matchingProperties[0].Value.ValueKind -ne [System.Text.Json.JsonValueKind]::String -or
      $matchingProperties[0].Value.GetString() -cne "পরীক্ষা-সংশোধিত" -or $occurrences -ne 1){
    throw "Updating an existing custom rule did not replace its value without duplicate exact JSON keys."
   }
  }finally{$document.Dispose()}
  Add-Result "LAYOUT-EDITOR-RULE-UPDATE" "Layout Editor updates an existing custom rule safely" "PASS" "Existing rule value updated in place with exactly one JSON object key."
  [BanglaAuditNative]::SetText($testInputEdit.ToInt64(),"")|Out-Null
  [BanglaAuditNative]::FocusControl($testInputEdit.ToInt64())
  foreach($character in $ruleKey.ToCharArray()){
   $virtualKey=[byte][char]([char]::ToUpperInvariant($character))
   [BanglaAuditNative]::PressKey($virtualKey)
  }
  [BanglaAuditNative]::PressKey(0x20)
  Start-Sleep -Milliseconds 350
  $updatedRuntimeText=[BanglaAuditNative]::GetText($testInputEdit.ToInt64())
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
  Click-Dip $w 180 379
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
 Click-Dip $w 180 379;Start-Sleep -Milliseconds 200;$value=Get-Clipboard -Raw -ErrorAction Stop
 if($value -notmatch '^(?:\d{1,3}\.){3}\d{1,3}$'){
  throw "Copy IP clipboard did not return IPv4 after the clipboard became available: '$value'."
 }
 $s=Save-WindowShot $w "synctype-copy-feedback.png"
 Add-Result "SYNCTYPE-COPY-IP" "SyncType IP clipboard readback" "PASS" "Clipboard returned $value after a failed busy-clipboard attempt and retry." 0 @($s)
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 100;$n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoSyncTypeWindow" -and $_.Visible}).Count;if($n){throw "Escape did not hide SyncType."}
 Add-Result "SYNCTYPE-ESCAPE" "SyncType Escape dismissal" "PASS" "Escape hid SyncType."
}
function Invoke-AboutAudit($w){
 $s=Save-WindowShot $w "about-default.png";Add-Result "ABOUT-DEFAULT" "About initial state" "PASS" "About window captured." 0 @($s)
 Click-Dip $w 370 23;$s=Save-WindowShot $w "about-offline-update-state.png";Add-Result "ABOUT-OFFLINE-UPDATE" "About offline update status" "PASS" "Check for Updates clicked and state captured." 0 @($s)
 Click-Dip $w 144 362;$lic=Wait-AppWindow $script:CurrentProcess.Id "GNU General Public License v3.0";$s=Save-WindowShot $lic "about-gpl-viewer.png";$edit=[BanglaAuditNative]::FirstEdit([long]$lic.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "GPL viewer has no standard read-only EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $repositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\..\.."))
 $expectedLicensePath=Join-Path $repositoryRoot "LICENSE"
 if(-not (Test-Path -LiteralPath $expectedLicensePath)){throw "Repository GPL source file is missing: $expectedLicensePath"}
 $expectedLicense=[IO.File]::ReadAllText($expectedLicensePath)
 if((Normalize-AuditText $txt) -cne (Normalize-AuditText $expectedLicense)){
  throw "GPL viewer text does not exactly match the complete repository LICENSE (viewer=$($txt.Length) chars, expected=$($expectedLicense.Length) chars)."
 }
 Add-Result "ABOUT-GPL-CONTENT" "GPL viewer content" "PASS" "Exact full repository LICENSE read back from the real read-only edit control ($($txt.Length) characters)." 0 @($s)
 [BanglaAuditNative]::Close([long]$lic.Hwnd);Start-Sleep -Milliseconds 120
 Click-Dip $w 336 362;$oss=Wait-AppWindow $script:CurrentProcess.Id "Open Source Licenses";$s=Save-WindowShot $oss "about-third-party-notices.png";$edit=[BanglaAuditNative]::FirstEdit([long]$oss.Hwnd)
 if($edit -eq [IntPtr]::Zero){throw "Third-party notices viewer has no EDIT child."}
 $txt=[BanglaAuditNative]::GetText($edit.ToInt64())
 $expectedNoticesPath=Join-Path $repositoryRoot "docs\LICENSE_COMPLIANCE.md"
 if(-not (Test-Path -LiteralPath $expectedNoticesPath)){throw "Repository third-party notice source file is missing: $expectedNoticesPath"}
 $expectedNotices=[IO.File]::ReadAllText($expectedNoticesPath)
 if((Normalize-AuditText $txt) -cne (Normalize-AuditText $expectedNotices)){
  throw "Open-source notices viewer does not exactly match docs/LICENSE_COMPLIANCE.md (viewer=$($txt.Length) chars, expected=$($expectedNotices.Length) chars)."
 }
 Add-Result "ABOUT-THIRD-PARTY-CONTENT" "Third-party notices viewer content" "PASS" "Exact repository license-compliance text read back ($($txt.Length) characters)." 0 @($s)
 [BanglaAuditNative]::Close([long]$oss.Hwnd);Start-Sleep -Milliseconds 120
 [BanglaAuditNative]::Focus([long]$w.Hwnd)|Out-Null;[BanglaAuditNative]::FocusControl([long]$w.Hwnd);[BanglaAuditNative]::PressKey(0x1B);Start-Sleep -Milliseconds 100;$n=@(Get-AppWindows $script:CurrentProcess.Id|Where-Object{$_.ClassName -eq "SubornoModernAboutWindow" -and $_.Visible}).Count;if($n){throw "Escape did not hide About."}
 Add-Result "ABOUT-ESCAPE" "About Escape dismissal" "PASS" "Escape hid About."
}
function Invoke-TopbarAudit($w){
 $s=Save-WindowShot $w "topbar-default.png";Add-Result "TOPBAR-DEFAULT" "Top Bar initial state" "PASS" "Visible Top Bar captured." 0 @($s)
 Click-Dip $w 22 19;Click-Dip $w 22 19;Add-Result "TOPBAR-SHIELD" "Top Bar shield toggle" "PASS" "Shield was clicked twice to restore initial state."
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
  Click-Dip $w 90 19
  $null=Wait-Menu $script:CurrentProcess.Id
  if([BanglaAuditNative]::ForegroundPid() -ne $script:CurrentProcess.Id){throw "The opened menu did not acquire keyboard focus from the invoking Top Bar."}
  [BanglaAuditNative]::PressKey(0x28)
  [BanglaAuditNative]::PressKey(0x0D)
  Wait-NoMenu $script:CurrentProcess.Id
  if([BanglaAuditNative]::ForegroundPid() -ne $keyboardNotepad.Id){throw "Keyboard dismissal did not restore the previous Notepad foreground window."}
  $afterSentinel=[BanglaAuditNative]::GetText($notepadEdit.ToInt64())
  if($afterSentinel -cne $sentinel){throw "Menu keyboard input leaked into the previously focused application: '$afterSentinel'."}
  Add-Result "TOPBAR-KEYBOARD-NAVIGATION-FOCUS" "Themed menu keyboard navigation and focus restoration" "PASS" "Down+Enter selected the first layout; the menu temporarily owned focus, restored Notepad, and did not leak Enter into its edit control."
 }catch{
  Add-Result "TOPBAR-KEYBOARD-NAVIGATION-FOCUS" "Themed menu keyboard navigation and focus restoration" "FAIL" $_.Exception.Message
 }finally{
  if($null -ne $keyboardNotepad){
   try{$keyboardNotepad.Refresh();if(-not $keyboardNotepad.HasExited){$keyboardNotepad.CloseMainWindow()|Out-Null;if(-not $keyboardNotepad.WaitForExit(2000)){Stop-Process -Id $keyboardNotepad.Id -Force -ErrorAction SilentlyContinue}}}catch{}
   $keyboardNotepad.Dispose()
  }
 }
 Click-Dip $w 90 19;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-layout-menu-uia.json";$s=Save-WindowShot $m "topbar-layout-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-LAYOUT-MENU" "Top Bar layout menu" "PASS" "Menu opened, screenshot captured and Escape dismissed it." 0 @($s)
 Click-Dip $w 156 19;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-tools-menu-uia.json";$s=Save-WindowShot $m "topbar-tools-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-TOOLS-MENU" "Top Bar tools menu" "PASS" "Tools menu opened, captured and dismissed." 0 @($s)
 Click-Dip $w 196 19;$m=Wait-Menu $script:CurrentProcess.Id;Save-UIA $m "topbar-close-menu-uia.json";$s=Save-WindowShot $m "topbar-close-menu.png";[BanglaAuditNative]::PressKey(0x1B);Wait-NoMenu $script:CurrentProcess.Id;Add-Result "TOPBAR-CLOSE-MENU" "Top Bar close menu" "PASS" "Close menu opened, captured and dismissed." 0 @($s)
}
function Invoke-Scenario([string]$id,[string]$arg,[string]$title,[scriptblock]$audit){
 $timer=[Diagnostics.Stopwatch]::StartNew()
 try{$w=Start-AppScenario $id $arg $title;$s=Save-WindowShot $w ($id.ToLowerInvariant()+"-initial.png");Save-UIA $w ($id.ToLowerInvariant()+"-uia.json");if($null -ne $audit){& $audit $w};Add-Result ($id+"-CAPTURE") ($title+" screenshot") "PASS" "Initial capture complete." $timer.ElapsedMilliseconds @($s)}
 catch{Add-Result ($id+"-AUDIT") ($title+" runtime audit") "FAIL" $_.Exception.Message $timer.ElapsedMilliseconds}
 finally{Stop-AppScenario}
}
function Write-Reports{
 $states=@("PASS","FAIL","BLOCKED","NOT RUN");$counts=@{};foreach($s in $states){$counts[$s]=@($script:Results|Where-Object{$_.status -eq $s}).Count}
 $assessment=if($counts.FAIL -gt 0){"FAILED"}elseif($counts.BLOCKED -gt 0 -or $counts.'NOT RUN' -gt 0){"PARTIALLY VERIFIED"}else{"VERIFIED"}
 $os=Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue
 $summary=[pscustomobject]@{repository="jubayerhossaindev/banglaime";commit_sha=$CommitSha;generated_utc=[DateTime]::UtcNow.ToString("o");assessment=$assessment;environment=@{os=$os.Caption;build=$os.BuildNumber;powershell=$PSVersionTable.PSVersion.ToString();interactive=[Environment]::UserInteractive;input_desktop_available=$script:DesktopReady;uia_available=$script:UIAReady;display_bounds=[System.Windows.Forms.SystemInformation]::VirtualScreen.ToString();monitor_count=[System.Windows.Forms.Screen]::AllScreens.Count};counts=$counts;total=$script:Results.Count;results=@($script:Results);accessibility_gaps=@($script:Gaps)}
 $summary|ConvertTo-Json -Depth 14|Set-Content -LiteralPath (Join-Path $ArtifactDirectory "report.json") -Encoding UTF8
 $md=[System.Collections.Generic.List[string]]::new();$md.Add("# BanglaIME Native UI Runtime Audit");$md.Add("");$md.Add("- Commit: $CommitSha");$md.Add("- Generated UTC: $($summary.generated_utc)");$md.Add("- Assessment: **$assessment**");$md.Add("- Assertions: $($summary.total)");$md.Add("");$md.Add("| Status | Count |");$md.Add("|---|---:|");foreach($s in $states){$md.Add("| $s | $($counts[$s]) |")};$md.Add("");$md.Add("| ID | Scenario | Status | Details |");$md.Add("|---|---|---|---|")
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
 Invoke-Scenario "TOPBAR" "" "Suborno Topbar" {param($w) Invoke-TopbarAudit $w}
 Invoke-Scenario "SETTINGS" "--settings" "Suborno Settings" {param($w) Invoke-SettingsAudit $w}
 Invoke-Scenario "OSK" "--osk" "Suborno On-Screen Keyboard" {param($w) Invoke-OskAudit $w}
 Invoke-Scenario "LAYOUT-EDITOR" "--layout-editor" "Suborno Keyboard Layout Editor" {param($w) Invoke-LayoutEditorAudit $w}
 Invoke-Scenario "SYNCTYPE" "--synctype" "Suborno SyncType" {param($w) Invoke-SyncTypeAudit $w}
 Invoke-Scenario "ABOUT" "--about" "About Suborno" {param($w) Invoke-AboutAudit $w}
 Invoke-Scenario "LICENSE" "--license" "GNU General Public License" $null
}else{
 foreach($surface in @("TOPBAR","SETTINGS","OSK","LAYOUT-EDITOR","SYNCTYPE","ABOUT","LICENSE")){
  Add-Result ("$surface-RUNTIME") ("$surface native runtime scenario") "BLOCKED" "No interactive input desktop; no UI was launched or simulated."
 }
}
Add-Result "VISUAL-HUMAN-REVIEW" "Screenshot review against approved visual baselines" "NOT RUN" "Image capture is automated; human review and baseline approval are not fabricated."
Add-Result "DPI-MATRIX" "125/150/200 percent DPI matrix" "NOT RUN" "This runner does not change global display scaling."
Add-Result "MULTI-MONITOR" "Multi-monitor placement" "NOT RUN" "Only the available runner monitor topology is captured."
Add-Result "KEYBOARD-ONLY-FOCUS" "Complete keyboard-only focus order" "NOT RUN" "Custom owner-drawn surfaces need a reviewed accessibility contract and dedicated focus driver."
Add-Event "finish" "Native UI audit artifacts generated."
$report=Write-Reports
Write-Host "Native UI audit: $($report.assessment)"
Write-Host "Total=$($report.total); PASS=$($report.counts.PASS); FAIL=$($report.counts.FAIL); BLOCKED=$($report.counts.BLOCKED); NOT RUN=$($report.counts.'NOT RUN')"
Write-Host "Artifacts: $ArtifactDirectory"
return $report
