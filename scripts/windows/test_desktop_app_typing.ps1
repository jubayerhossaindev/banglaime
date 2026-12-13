#requires -Version 5.1
param(
  [Parameter(Mandatory=$false)][string]$ProfileActivator,
  [Parameter(Mandatory=$true)][string]$ReportPath,
  [Parameter(Mandatory=$false)][switch]$OnlyWordPad,
  [Parameter(Mandatory=$false)][switch]$VerifyProfileRestoreAndFailureRecovery,
  [Parameter(Mandatory=$false)][switch]$UseTopbar,
  [Parameter(Mandatory=$false)][string]$SubornoExePath,
  [Parameter(Mandatory=$false)][string]$ProgressLogPath
)
$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($ProgressLogPath)) { $ProgressLogPath = ($ReportPath + ".progress.log") }
$script:TopbarProgressLogPath = $ProgressLogPath
function Write-TopbarProgress([string]$Message) {
  if (-not $UseTopbar) { return }
  $entry = "{0:o} {1}{2}" -f [DateTime]::UtcNow, $Message, [Environment]::NewLine
  [IO.File]::AppendAllText($script:TopbarProgressLogPath, $entry, [Text.UTF8Encoding]::new($false))
  Write-Host "[TOPBAR] $Message"
}
if ($UseTopbar) {
  [IO.File]::WriteAllText($script:TopbarProgressLogPath, "", [Text.UTF8Encoding]::new($false))
  Write-TopbarProgress "Script entered; initializing native mouse and keyboard interop."
}
Add-Type -AssemblyName System.Windows.Forms
Write-TopbarProgress "Windows Forms assembly loaded."

$code = @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
public static class SubornoPhysicalKeyboard {
  [StructLayout(LayoutKind.Sequential)]
  private struct MOUSEINPUT {
    public int dx;
    public int dy;
    public uint mouseData;
    public uint dwFlags;
    public uint time;
    public UIntPtr dwExtraInfo;
  }
  [StructLayout(LayoutKind.Sequential)]
  private struct KEYBDINPUT {
    public ushort wVk;
    public ushort wScan;
    public uint dwFlags;
    public uint time;
    public UIntPtr dwExtraInfo;
  }
  [StructLayout(LayoutKind.Explicit)]
  private struct INPUTUNION {
    [FieldOffset(0)] public MOUSEINPUT mi;
    [FieldOffset(0)] public KEYBDINPUT ki;
  }
  [StructLayout(LayoutKind.Sequential)]
  private struct INPUT {
    public uint type;
    public INPUTUNION U;
  }
  [DllImport("user32.dll", SetLastError=true)] static extern uint SendInput(uint count, INPUT[] inputs, int size);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr hwnd, StringBuilder className, int maxCount);
  [DllImport("user32.dll", EntryPoint="SendMessageW")]
  static extern IntPtr SendMessage(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);
  public static string GetWindowClassName(IntPtr hwnd) {
    StringBuilder className=new StringBuilder(256);
    if(hwnd==IntPtr.Zero || GetClassName(hwnd,className,className.Capacity)<=0)
      throw new InvalidOperationException("GetClassName failed for HWND "+hwnd);
    return className.ToString();
  }
  public static uint GetRichEditEditStyle(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) throw new InvalidOperationException("Cannot query Rich Edit style for a null HWND.");
    // EM_GETEDITSTYLE = WM_USER + 205; SES_USECTF = 0x00010000.
    return unchecked((uint)SendMessage(hwnd,0x04CD,IntPtr.Zero,IntPtr.Zero).ToInt64());
  }
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
  [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr hwnd);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern short VkKeyScanExW(char ch, IntPtr hkl);
  [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr LoadKeyboardLayoutW(string id, uint flags);
  [DllImport("user32.dll")] static extern IntPtr ActivateKeyboardLayout(IntPtr hkl, uint flags);
  [DllImport("user32.dll", EntryPoint="GetKeyboardLayoutList", SetLastError=true)]
  static extern int GetKeyboardLayoutList(int count, [Out] IntPtr[] layouts);
  [DllImport("user32.dll")] static extern IntPtr GetKeyboardLayout(uint threadId);
  public static IntPtr GetThreadKeyboardLayout(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) throw new Exception("Cannot query keyboard layout for a null window.");
    uint processId;
    uint threadId=GetWindowThreadProcessId(hwnd,out processId);
    if(threadId==0) throw new Exception("GetWindowThreadProcessId failed for HWND "+hwnd);
    return GetKeyboardLayout(threadId);
  }
  public static uint GetWindowProcessId(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) throw new Exception("Cannot query process ID for a null window.");
    uint processId;
    if(GetWindowThreadProcessId(hwnd,out processId)==0)
      throw new Exception("GetWindowThreadProcessId failed for HWND "+hwnd);
    return processId;
  }
  public static string GetChildWindowDiagnostics(IntPtr root) {
    List<string> descriptions=new List<string>();
    EnumChildWindows(root,delegate(IntPtr child,IntPtr extra) {
      StringBuilder name=new StringBuilder(256);
      GetClassName(child,name,name.Capacity);
      RECT rect; GetWindowRect(child,out rect);
      uint pid; uint tid=GetWindowThreadProcessId(child,out pid);
      descriptions.Add(name+" HWND=0x"+child.ToInt64().ToString("X")+
        " TID="+tid+" bounds="+(rect.Right-rect.Left)+"x"+(rect.Bottom-rect.Top));
      return true;
    },IntPtr.Zero);
    return descriptions.Count==0?"<no child windows>":string.Join("; ",descriptions.ToArray());
  }
  public static IntPtr FocusTextEditor(IntPtr root) {
    if(root==IntPtr.Zero) throw new Exception("WordPad root window is null.");
    IntPtr editor=IntPtr.Zero;
    long largestVisibleEditorArea=0;
    EnumChildWindows(root,delegate(IntPtr child,IntPtr extra) {
      StringBuilder name=new StringBuilder(256);
      if(GetClassName(child,name,name.Capacity)>0 && IsWindowVisible(child)) {
        string cls=name.ToString();
        if(string.Equals(cls,"RICHEDIT50W",StringComparison.OrdinalIgnoreCase) ||
           string.Equals(cls,"RICHEDIT20W",StringComparison.OrdinalIgnoreCase) ||
           string.Equals(cls,"RICHEDIT",StringComparison.OrdinalIgnoreCase) ||
           string.Equals(cls,"RichEditD2DPT",StringComparison.OrdinalIgnoreCase) ||
           string.Equals(cls,"RICHEDIT60W",StringComparison.OrdinalIgnoreCase)) {
          RECT rect;
          if(GetWindowRect(child,out rect)) {
            long width=Math.Max(0,rect.Right-rect.Left);
            long height=Math.Max(0,rect.Bottom-rect.Top);
            long area=width*height;
            if(area>largestVisibleEditorArea) {
              largestVisibleEditorArea=area;
              editor=child;
            }
          }
        }
      }
      return true;
    },IntPtr.Zero);
    if(editor==IntPtr.Zero)
      throw new Exception("Could not find a visible WordPad Rich Edit child. Child windows: "+GetChildWindowDiagnostics(root));
    uint rootPid; uint targetThread=GetWindowThreadProcessId(root,out rootPid);
    uint currentThread=GetCurrentThreadId();
    IntPtr oldForeground=GetForegroundWindow();
    uint oldPid; uint foregroundThread=oldForeground==IntPtr.Zero?0:GetWindowThreadProcessId(oldForeground,out oldPid);
    bool attachedTarget=false,attachedForeground=false;
    try {
      if(targetThread!=0 && targetThread!=currentThread)
        attachedTarget=AttachThreadInput(currentThread,targetThread,true);
      if(foregroundThread!=0 && foregroundThread!=currentThread && foregroundThread!=targetThread)
        attachedForeground=AttachThreadInput(currentThread,foregroundThread,true);
      ShowWindow(root,9);
      BringWindowToTop(root);
      SetForegroundWindow(root);
      SetFocus(editor);
      for(int i=0;i<40;i++) {
        GUITHREADINFO info=new GUITHREADINFO();
        info.cbSize=Marshal.SizeOf(typeof(GUITHREADINFO));
        if(GetGUIThreadInfo(targetThread,ref info) &&
           GetForegroundWindow()==root && info.hwndFocus==editor) return editor;
        Thread.Sleep(50);
      }
      GUITHREADINFO finalInfo=new GUITHREADINFO();
      finalInfo.cbSize=Marshal.SizeOf(typeof(GUITHREADINFO));
      GetGUIThreadInfo(targetThread,ref finalInfo);
      throw new Exception("WordPad did not retain foreground editor focus. foreground=0x"+
        GetForegroundWindow().ToInt64().ToString("X")+", root=0x"+root.ToInt64().ToString("X")+
        ", active=0x"+finalInfo.hwndActive.ToInt64().ToString("X")+
        ", focus=0x"+finalInfo.hwndFocus.ToInt64().ToString("X")+
        ", expected editor=0x"+editor.ToInt64().ToString("X")+
        ". Child windows: "+GetChildWindowDiagnostics(root));
    } finally {
      if(attachedForeground) AttachThreadInput(currentThread,foregroundThread,false);
      if(attachedTarget) AttachThreadInput(currentThread,targetThread,false);
    }
  }

  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr hwnd);
  [DllImport("user32.dll")] static extern bool BringWindowToTop(IntPtr hwnd);
  [DllImport("user32.dll")] static extern IntPtr SetFocus(IntPtr hwnd);
  [DllImport("user32.dll")] static extern bool AttachThreadInput(uint fromThread, uint toThread, bool attach);
  [StructLayout(LayoutKind.Sequential)]
  private struct GUITHREADINFO {
    public int cbSize; public uint flags;
    public IntPtr hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret;
    public RECT rcCaret;
  }
  [DllImport("user32.dll", SetLastError=true)]
  static extern bool GetGUIThreadInfo(uint threadId, ref GUITHREADINFO info);
  private delegate bool EnumChildWindowsProc(IntPtr hwnd, IntPtr lParam);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, EnumChildWindowsProc callback, IntPtr extra);
  private delegate bool EnumWindowsProc(IntPtr hwnd, IntPtr lParam);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumWindowsProc callback, IntPtr extra);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hwnd);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);
  public static IntPtr[] GetVisibleWindowsForClass(string expectedClassName) {
    List<IntPtr> windows=new List<IntPtr>();
    EnumWindows(delegate(IntPtr hwnd, IntPtr extra) {
      if(!IsWindowVisible(hwnd)) return true;
      StringBuilder className=new StringBuilder(256);
      if(GetClassName(hwnd,className,className.Capacity)>0 &&
         string.Equals(className.ToString(),expectedClassName,StringComparison.Ordinal))
        windows.Add(hwnd);
      return true;
    },IntPtr.Zero);
    return windows.ToArray();
  }
  public static IntPtr[] GetWindowsForClassIncludingHidden(string expectedClassName) {
    List<IntPtr> windows=new List<IntPtr>();
    EnumWindows(delegate(IntPtr hwnd, IntPtr extra) {
      StringBuilder className=new StringBuilder(256);
      if(GetClassName(hwnd,className,className.Capacity)>0 &&
         string.Equals(className.ToString(),expectedClassName,StringComparison.Ordinal))
        windows.Add(hwnd);
      return true;
    },IntPtr.Zero);
    return windows.ToArray();
  }
  public static void RequestWindowClose(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero || !PostMessage(hwnd,0x0010,IntPtr.Zero,IntPtr.Zero))
      throw new InvalidOperationException("PostMessage(WM_CLOSE) failed for HWND "+hwnd+
        "; Win32 error "+Marshal.GetLastWin32Error());
  }
  public static int[] GetWindowBounds(IntPtr hwnd) {
    RECT rect;
    if(hwnd==IntPtr.Zero || !GetWindowRect(hwnd,out rect))
      throw new InvalidOperationException("GetWindowRect failed for HWND "+hwnd);
    return new int[]{rect.Left,rect.Top,rect.Right,rect.Bottom};
  }
  public static int GetDpi(IntPtr hwnd) {
    uint dpi=GetDpiForWindow(hwnd);
    return dpi==0?96:(int)dpi;
  }
  public static void ClickScreen(int x,int y) {
    if(!SetCursorPos(x,y))
      throw new InvalidOperationException("SetCursorPos failed: "+Marshal.GetLastWin32Error());
    INPUT[] inputs=new INPUT[2];
    inputs[0].type=0;
    inputs[0].U.mi.dwFlags=0x0002;
    inputs[1].type=0;
    inputs[1].U.mi.dwFlags=0x0004;
    uint sent=SendInput((uint)inputs.Length,inputs,Marshal.SizeOf(typeof(INPUT)));
    if(sent!=(uint)inputs.Length)
      throw new InvalidOperationException("SendInput delivered "+sent+" of "+inputs.Length+" mouse events; Win32 error "+Marshal.GetLastWin32Error());
    Thread.Sleep(100);
  }
  public static IntPtr[] GetVisibleWindowsForProcess(string processName) {
    List<IntPtr> windows=new List<IntPtr>();
    EnumWindows(delegate(IntPtr hwnd, IntPtr extra) {
      if(!IsWindowVisible(hwnd)) return true;
      uint processId;
      GetWindowThreadProcessId(hwnd,out processId);
      if(processId==0) return true;
      try {
        using(Process process=Process.GetProcessById((int)processId)) {
          if(string.Equals(process.ProcessName,processName,StringComparison.OrdinalIgnoreCase))
            windows.Add(hwnd);
        }
      } catch(ArgumentException) {
        // The owning process can exit while the desktop window list is enumerated.
      }
      return true;
    },IntPtr.Zero);
    return windows.ToArray();
  }
  public static void CloseWindow(IntPtr hwnd) {
    if(hwnd!=IntPtr.Zero) PostMessage(hwnd,0x0010,IntPtr.Zero,IntPtr.Zero);
  }
  [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr hwnd, int cmd);
  [StructLayout(LayoutKind.Sequential)] private struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] private struct POINT { public int X, Y; }
  [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
  [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr hwnd, ref POINT point);
  [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
  public static IntPtr ActivateUS() {
    // Load the US substitute only for VkKeyScanExW. Do not activate en-US:
    // the focused application must retain the Bengali (Bangladesh) LANGID.
    IntPtr h=LoadKeyboardLayoutW("00000409",0x80);
    if(h==IntPtr.Zero) throw new Exception("English US substitute keyboard table unavailable");
    return h;
  }
  public static IntPtr RequestBengaliInputLanguage(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) throw new Exception("Cannot select Bengali input language for a null window.");
    const ushort bengaliBangladeshLangId=0x0845;
    const uint WM_INPUTLANGCHANGEREQUEST=0x0050;
    int count=GetKeyboardLayoutList(0,null);
    if(count<=0) throw new Exception("GetKeyboardLayoutList returned no layouts; error "+Marshal.GetLastWin32Error());
    IntPtr[] layouts=new IntPtr[count];
    int fetched=GetKeyboardLayoutList(count,layouts);
    if(fetched<=0) throw new Exception("Could not enumerate keyboard layouts; error "+Marshal.GetLastWin32Error());
    IntPtr bengali=IntPtr.Zero;
    for(int i=0;i<fetched;i++) {
      if(unchecked((ushort)layouts[i].ToInt64())==bengaliBangladeshLangId) { bengali=layouts[i]; break; }
    }
    if(bengali==IntPtr.Zero) {
      // KLID 00000445 is only accepted when Windows resolves it to LANGID 0x0845;
      // do not accidentally select Bangla (India), LANGID 0x0445.
      IntPtr loaded=LoadKeyboardLayoutW("00000445",0x80);
      if(loaded!=IntPtr.Zero && unchecked((ushort)loaded.ToInt64())==bengaliBangladeshLangId) bengali=loaded;
      if(bengali==IntPtr.Zero) {
        count=GetKeyboardLayoutList(0,null);
        if(count>0) {
          layouts=new IntPtr[count];
          fetched=GetKeyboardLayoutList(count,layouts);
          for(int i=0;i<fetched;i++) {
            if(unchecked((ushort)layouts[i].ToInt64())==bengaliBangladeshLangId) { bengali=layouts[i]; break; }
          }
        }
      }
    }
    if(bengali==IntPtr.Zero)
      throw new Exception("No loaded Bengali (Bangladesh) HKL (LANGID 0x0845) is available to the target process.");

    uint processId;
    uint threadId=GetWindowThreadProcessId(hwnd,out processId);
    if(threadId==0) throw new Exception("Could not identify the target window's GUI thread.");
    // Windows documents WM_INPUTLANGCHANGEREQUEST as a posted message.
    // Posting avoids running DefWindowProc synchronously on a foreign UI thread.
    if(!PostMessage(hwnd,WM_INPUTLANGCHANGEREQUEST,IntPtr.Zero,bengali))
      throw new Exception("PostMessage(WM_INPUTLANGCHANGEREQUEST) for LANGID 0x0845 failed; error "+Marshal.GetLastWin32Error());

    for(int attempt=0;attempt<40;attempt++) {
      IntPtr current=GetKeyboardLayout(threadId);
      if(unchecked((ushort)current.ToInt64())==bengaliBangladeshLangId) return current;
      Thread.Sleep(50);
    }
    IntPtr actual=GetKeyboardLayout(threadId);
    throw new Exception("Target application did not adopt Bengali (Bangladesh) input language; thread HKL=0x"+
      actual.ToInt64().ToString("X")+", requested HKL=0x"+bengali.ToInt64().ToString("X")+".");
  }
  public static void Foreground(IntPtr h) { if(h!=IntPtr.Zero){ShowWindow(h,9);SetForegroundWindow(h);} }
  public static void ClickClientCenter(IntPtr h, bool requestBengaliLanguage=true) {
    if(h==IntPtr.Zero) throw new Exception("Target application window handle is zero");
    ShowWindow(h,3);
    SetForegroundWindow(h);
    Thread.Sleep(150);
    RECT r;
    if(!GetClientRect(h,out r)) throw new Exception("GetClientRect failed");
    POINT p=new POINT(); p.X=(r.Right-r.Left)/2; p.Y=(r.Bottom-r.Top)/2;
    if(!ClientToScreen(h,ref p)) throw new Exception("ClientToScreen failed");
    SetCursorPos(p.X,p.Y);
    mouse_event(0x0002,0,0,0,UIntPtr.Zero);
    mouse_event(0x0004,0,0,0,UIntPtr.Zero);
    Thread.Sleep(150);
    if(requestBengaliLanguage) RequestBengaliInputLanguage(h);
  }
  public static void ClickTextEditor(IntPtr editor) {
    if(editor==IntPtr.Zero) throw new Exception("Text editor HWND is zero.");
    RECT r;
    if(!GetClientRect(editor,out r)) throw new Exception("GetClientRect failed for text editor HWND "+editor);
    POINT p=new POINT(); p.X=(r.Right-r.Left)/2; p.Y=(r.Bottom-r.Top)/2;
    if(!ClientToScreen(editor,ref p)) throw new Exception("ClientToScreen failed for text editor HWND "+editor);
    if(!SetCursorPos(p.X,p.Y)) throw new Exception("SetCursorPos failed for text editor: "+Marshal.GetLastWin32Error());
    mouse_event(0x0002,0,0,0,UIntPtr.Zero);
    mouse_event(0x0004,0,0,0,UIntPtr.Zero);
    Thread.Sleep(150);
  }
  static void Key(byte vk,bool up) {
    INPUT input=new INPUT();
    input.type=1; // INPUT_KEYBOARD
    input.U.ki.wVk=vk;
    input.U.ki.dwFlags=up?0x0002u:0u; // KEYEVENTF_KEYUP
    uint sent=SendInput(1,new INPUT[]{input},Marshal.SizeOf(typeof(INPUT)));
    if(sent!=1)
      throw new Exception("SendInput delivered "+sent+" of 1 keyboard event for VK 0x"+
        vk.ToString("X2")+"; Win32 error "+Marshal.GetLastWin32Error());
  }
  public static void Press(byte vk){Key(vk,false);Key(vk,true);}
  public static void Chord(byte modifier,byte key){Key(modifier,false);Press(key);Key(modifier,true);}
  public static void PressWindowsSpace(){
    Key(0x5B,false); // VK_LWIN
    try { Thread.Sleep(50); Press(0x20); Thread.Sleep(250); }
    finally { Key(0x5B,true); }
    Thread.Sleep(350);
  }
  public static void Type(string text,IntPtr hkl) {
    foreach(char c in text) {
      if(c==' '){Press(0x20);Thread.Sleep(50);continue;}
      short v=VkKeyScanExW(c,hkl); if(v==-1)throw new Exception("Cannot map key "+c);
      ushort m=unchecked((ushort)v); byte mods=(byte)(m>>8); byte vk=(byte)(m&255);
      if((mods&1)!=0)Key(0xA0,false);
      if((mods&2)!=0)Key(0xA2,false);
      if((mods&4)!=0)Key(0xA4,false);
      Press(vk);
      if((mods&4)!=0)Key(0xA4,true);
      if((mods&2)!=0)Key(0xA2,true);
      if((mods&1)!=0)Key(0xA0,true);
      Thread.Sleep(50);
    }
  }
}
'@
Write-TopbarProgress "Compiling native input/window interop."
Add-Type -TypeDefinition $code -Language CSharp
Write-TopbarProgress "Native input/window interop compiled."

$amarSonarBangla = ([string][char]0x0986 + [char]0x09AE + [char]0x09BE + [char]0x09B0 +
  " " + [char]0x09B8 + [char]0x09CB + [char]0x09A8 + [char]0x09BE + [char]0x09B0 +
  " " + [char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")
$profiles = @(
  @{Name="Borno Phonetic";Guid="{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}";Input="amar sonar bangla ";Expected=$amarSonarBangla},
  @{Name="Avro Phonetic";Guid="{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}";Input="amar sonar bangla ";Expected=$amarSonarBangla},
  @{Name="Khipro";Guid="{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}";Input="baxla ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")},
  @{Name="National (Jatiyo)";Guid="{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}";Input="hfQVf ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")},
  @{Name="Probhat";Guid="{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}";Input="baLla ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")}
)
$report = New-Object System.Collections.Generic.List[string]
$report.Add("Suborno real desktop typing tests; LANGID=0x0845")
Write-TopbarProgress "Preparing E2E profile list and loading English (US) keyboard."
$hkl = [SubornoPhysicalKeyboard]::ActivateUS()
Write-TopbarProgress "English (US) keyboard layout activated for physical keystroke injection."
$activator = $null
if($UseTopbar) {
  if([string]::IsNullOrWhiteSpace($SubornoExePath)) {
    throw "-SubornoExePath is required when -UseTopbar is specified."
  }
  $SubornoExePath = (Resolve-Path -LiteralPath $SubornoExePath).Path
  $profiles = @($profiles | Where-Object { $_.Name -in @("Borno Phonetic","Avro Phonetic") })
  if($profiles.Count -ne 2) {
    throw "Top Bar E2E must include exactly the Borno and Avro profiles."
  }
  $report.Add("Activation path: physical Top Bar mouse clicks; read-only TSF profile verification.")
  $report.Add("Layouts: Borno Phonetic, Avro Phonetic")
  Write-TopbarProgress "Top Bar mode configured with exactly two profiles: Borno and Avro."
} else {
  if([string]::IsNullOrWhiteSpace($ProfileActivator)) {
    throw "-ProfileActivator is required unless -UseTopbar is specified."
  }
  $activator = (Resolve-Path -LiteralPath $ProfileActivator).Path
  $report.Add("Activation path: isolated TSF profile activator.")
}
$script:ProfileActivationCount = 0
$script:LastActivatedProfileGuid = $null
$script:SelectedSubornoProfileGuid = $null
$script:SubornoProfileSelectedBySwitcher = $false
$script:ActivationHostProcess = $null
$script:SubornoTopbarProcess = $null
$script:ProfileRecoveryChecksCompleted = $false


function Invoke-TopbarProcessBounded(
  [string]$FilePath,
  [string]$Arguments,
  [int]$TimeoutSeconds,
  [string]$Purpose
) {
  Write-TopbarProgress "Starting process: $Purpose"
  $startInfo = New-Object System.Diagnostics.ProcessStartInfo
  $startInfo.FileName = $FilePath
  $startInfo.Arguments = $Arguments
  $startInfo.UseShellExecute = $false
  $startInfo.WorkingDirectory = [IO.Path]::GetDirectoryName($FilePath)

  $process = [System.Diagnostics.Process]::Start($startInfo)
  if ($null -eq $process) {
    throw "$Purpose could not be started."
  }

  try {
    $processId = $process.Id
    if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
      $process.Refresh()
      if (-not $process.HasExited) {
        Write-TopbarProgress "TIMEOUT: $Purpose exceeded $TimeoutSeconds seconds; terminating PID $processId."
        & taskkill.exe /PID $processId /T /F 2>&1 | ForEach-Object { Write-TopbarProgress ([string]$_) }
        throw "$Purpose exceeded its $TimeoutSeconds-second timeout."
      }
    }

    # WaitForExit() without a timeout completes process-handle bookkeeping before
    # ExitCode is read. Starting through ProcessStartInfo also avoids the
    # Start-Process wrapper returning an empty ExitCode in this CI host.
    $process.WaitForExit()
    $process.Refresh()
    $exitCode = [int]$process.ExitCode
    Write-TopbarProgress "Process completed: $Purpose; exit code $exitCode."
    if ($exitCode -ne 0) {
      throw "$Purpose returned exit code $exitCode."
    }
    return $exitCode
  } finally {
    $process.Dispose()
  }
}

function Get-TopbarWindow {
  $windows = [SubornoPhysicalKeyboard]::GetVisibleWindowsForClass("SubornoFloatingTopbar")
  if($windows.Count -gt 0){return [IntPtr]$windows[0]}
  return [IntPtr]::Zero
}

function Get-TopbarMenuWindow {
  $windows = [SubornoPhysicalKeyboard]::GetVisibleWindowsForClass("SubornoThemedMenuPopup")
  if($windows.Count -gt 0){return [IntPtr]$windows[0]}
  return [IntPtr]::Zero
}

function Start-SubornoTopbarHost {
  if(-not $UseTopbar){return}

  # This is a clean, freshly installed CI job. The installer is invoked with
  # /VERYSILENT and its postinstall launch is explicitly skipped, so there is
  # no Suborno instance to stop here. Avoid spawning a separate --quit process:
  # RequestApplicationShutdown can wait on an existing UI thread indefinitely.
  $existingHostWindows = [SubornoPhysicalKeyboard]::GetWindowsForClassIncludingHidden("SubornoIME_TrayHostWindow")
  if($existingHostWindows.Count -gt 0) {
    throw "Unexpected pre-existing Suborno tray host detected in the fresh installer E2E job."
  }

  # Reproduce the exact field report: start with the IME disabled, then
  # select Avro from the Top Bar. Avro must persist/activate Bangla mode before
  # the first key is preflighted by the native TSF service.
  $settingsKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey("Software\Suborno")
  if ($null -eq $settingsKey) {
    throw "Could not open HKCU\Software\Suborno to seed the disabled-state Avro regression."
  }
  try {
    $settingsKey.SetValue("ImeEnabled", 0, [Microsoft.Win32.RegistryValueKind]::DWord)
    $settingsKey.SetValue("CurrentLayout", 1, [Microsoft.Win32.RegistryValueKind]::DWord)
  } finally {
    $settingsKey.Dispose()
  }
  $report.Add("[PASS] Regression precondition seeded: ImeEnabled=0 and initial layout=Borno.")
  Write-TopbarProgress "Seeded the exact English/IME-disabled startup state for the Avro regression."

  Write-TopbarProgress "Launching the freshly installed Suborno.exe directly; no pre-test --quit process is required."
  $script:SubornoTopbarProcess = Start-Process -FilePath $SubornoExePath -PassThru
  $until = [DateTime]::UtcNow.AddSeconds(20)
  $topbar = [IntPtr]::Zero
  do {
    $script:SubornoTopbarProcess.Refresh()
    if($script:SubornoTopbarProcess.HasExited) {
      throw "Suborno.exe exited before creating its Top Bar (exit $($script:SubornoTopbarProcess.ExitCode))."
    }
    $topbar = Get-TopbarWindow
    if($topbar -eq [IntPtr]::Zero){Start-Sleep -Milliseconds 250}
  } while($topbar -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
  if($topbar -eq [IntPtr]::Zero) {
    throw "SubornoFloatingTopbar did not become visible within 20 seconds."
  }
  $report.Add("[PASS] Suborno.exe created the visible SubornoFloatingTopbar window.")
  Write-TopbarProgress "Visible SubornoFloatingTopbar detected."
}

function Stop-SubornoTopbarHost {
  if(-not $UseTopbar -or $null -eq $script:SubornoTopbarProcess){return}
  try {
    $script:SubornoTopbarProcess.Refresh()
    if(-not $script:SubornoTopbarProcess.HasExited) {
      $hostWindows = [SubornoPhysicalKeyboard]::GetWindowsForClassIncludingHidden("SubornoIME_TrayHostWindow")
      foreach($hostWindow in $hostWindows) {
        [SubornoPhysicalKeyboard]::RequestWindowClose($hostWindow)
      }
      Write-TopbarProgress "Posted WM_CLOSE to $($hostWindows.Count) owned tray host window(s)."
      if(-not $script:SubornoTopbarProcess.WaitForExit(5000)) {
        Write-TopbarProgress "Graceful close did not finish in 5 seconds; terminating only the Suborno.exe process started by this test (PID $($script:SubornoTopbarProcess.Id))."
        Stop-Process -Id $script:SubornoTopbarProcess.Id -Force -ErrorAction Stop
        if(-not $script:SubornoTopbarProcess.WaitForExit(5000)) {
          throw "The test-owned Suborno.exe process did not exit after forced cleanup."
        }
      }
    }
    Write-TopbarProgress "The test-owned Suborno.exe host process has exited."
  } catch {
    Write-Warning "Could not cleanly stop the test-owned Suborno Top Bar host: $($_.Exception.Message)"
  }
  $script:SubornoTopbarProcess = $null
}

function Select-Layout-From-Topbar($p) {
  if(-not $UseTopbar){throw "Select-Layout-FromTopbar called outside -UseTopbar mode."}
  Write-TopbarProgress "Selecting $($p.Name): locating visible Top Bar window."
  $topbar = Get-TopbarWindow
  if($topbar -eq [IntPtr]::Zero){throw "Visible SubornoFloatingTopbar window was not found."}
  if((Get-TopbarMenuWindow) -ne [IntPtr]::Zero) {
    throw "A stale Suborno layout menu was already open before the click test."
  }

  $topbarBounds = [SubornoPhysicalKeyboard]::GetWindowBounds($topbar)
  $dpi = [SubornoPhysicalKeyboard]::GetDpi($topbar)
  $scale = { param([int]$value) [int][Math]::Floor((($value * $dpi) + 48) / 96) }

  # TopbarWindow::zoneRects_[1] begins after the 44-DIP shield zone and is
  # 92 DIP wide. Click its center using SendInput mouse-down/mouse-up events.
  $layoutX = $topbarBounds[0] + (& $scale 44) + (& $scale 46)
  $layoutY = $topbarBounds[1] + (& $scale 19)
  Write-TopbarProgress "Clicking Top Bar layout zone for $($p.Name) at screen ($layoutX,$layoutY), DPI $dpi."
  [SubornoPhysicalKeyboard]::ClickScreen($layoutX,$layoutY)

  $until = [DateTime]::UtcNow.AddSeconds(10)
  $menu = [IntPtr]::Zero
  do {
    $menu = Get-TopbarMenuWindow
    if($menu -eq [IntPtr]::Zero){Start-Sleep -Milliseconds 100}
  } while($menu -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
  if($menu -eq [IntPtr]::Zero) {
    throw "Clicking the Top Bar layout zone did not open SubornoThemedMenuPopup."
  }
  Write-TopbarProgress "Layout popup opened for $($p.Name)."

  # The actual menu source orders Borno first and Avro second. Read the
  # popup's real screen rectangle rather than assuming a fixed screen origin.
  $menuBounds = [SubornoPhysicalKeyboard]::GetWindowBounds($menu)
  $menuDpi = [SubornoPhysicalKeyboard]::GetDpi($menu)
  $rowIndex = if($p.Name -eq "Borno Phonetic"){0} elseif($p.Name -eq "Avro Phonetic"){1} else {
    throw "The Top Bar click test only maps Borno and Avro menu entries."
  }
  $rowOffset = 19 + (30 * $rowIndex)
  $menuX = [int](($menuBounds[0] + $menuBounds[2]) / 2)
  $menuY = $menuBounds[1] + [int][Math]::Floor((($rowOffset * $menuDpi) + 48) / 96)
  Write-TopbarProgress "Clicking $($p.Name) menu row at screen ($menuX,$menuY), menu DPI $menuDpi."
  [SubornoPhysicalKeyboard]::ClickScreen($menuX,$menuY)

  $until = [DateTime]::UtcNow.AddSeconds(10)
  do {
    $menu = Get-TopbarMenuWindow
    if($menu -ne [IntPtr]::Zero){Start-Sleep -Milliseconds 100}
  } while($menu -ne [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
  if($menu -ne [IntPtr]::Zero) {
    throw "The Top Bar layout menu remained open after selecting $($p.Name)."
  }
  Start-Sleep -Milliseconds 500
  # The menu closing confirms the selection action completed. A separate
  # verifier process cannot authoritatively query the focused application's
  # per-thread TSF profile; the following physical typing/readback in that
  # focused app is the end-to-end assertion.
  Write-TopbarProgress "Menu closed; the focused application's physical typing/readback will verify $($p.Name)."
  $report.Add("[INFO] Top Bar selected $($p.Name); focused-app typing/readback verification follows.")
  Write-Host "[INFO] Top Bar selected $($p.Name); focused-app typing/readback verification follows."
}

function Stop-ActivationHost {
  if($UseTopbar -or $null -eq $script:ActivationHostProcess){return}
  try {
    $script:ActivationHostProcess.Refresh()
    if(-not $script:ActivationHostProcess.HasExited) {
      Stop-Process -Id $script:ActivationHostProcess.Id -Force -ErrorAction Stop
      $null = $script:ActivationHostProcess.WaitForExit(5000)
    }
  } catch {
    Write-Warning "Could not cleanly stop the TSF activation host: $($_.Exception.Message)"
  }
  $script:ActivationHostProcess = $null
}

function Assert-ActivationHostAlive {
  if($UseTopbar) {
    if($null -eq $script:SubornoTopbarProcess) {
      throw "The Suborno topbar host process is not running."
    }
    $script:SubornoTopbarProcess.Refresh()
    if($script:SubornoTopbarProcess.HasExited) {
      throw "Suborno.exe topbar host exited unexpectedly with code $($script:SubornoTopbarProcess.ExitCode)."
    }
    if((Get-TopbarWindow) -eq [IntPtr]::Zero) {
      throw "SubornoFloatingTopbar is no longer visible."
    }
    return
  }
  if($null -eq $script:ActivationHostProcess) {
    throw "The STA TSF activation host is not running."
  }
  $script:ActivationHostProcess.Refresh()
  if($script:ActivationHostProcess.HasExited) {
    throw "The STA TSF activation host exited unexpectedly with code $($script:ActivationHostProcess.ExitCode)."
  }
}

function Ensure-TsfSessionRuntime {
  $sessionId = [Diagnostics.Process]::GetCurrentProcess().SessionId
  $ctfmon64 = Join-Path $env:WINDIR "System32\ctfmon.exe"
  if (-not (Test-Path -LiteralPath $ctfmon64)) {
    throw "Windows TSF runtime host is missing: $ctfmon64"
  }

  $findHosts = {
    @(Get-CimInstance -ClassName Win32_Process -Filter "Name='ctfmon.exe'" -ErrorAction Stop |
      Where-Object {
        $_.SessionId -eq $sessionId -and
        $_.ExecutablePath -and
        [string]::Equals(
          [IO.Path]::GetFullPath([string]$_.ExecutablePath),
          [IO.Path]::GetFullPath($ctfmon64),
          [StringComparison]::OrdinalIgnoreCase)
      })
  }
  $tsfHostProcesses = & $findHosts
  if ($tsfHostProcesses.Count -eq 0) {
    Write-Host "[DIAG] No 64-bit ctfmon.exe found in interactive session $sessionId; starting the Windows TSF host."
    Start-Process -FilePath $ctfmon64 | Out-Null
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
      Start-Sleep -Milliseconds 250
      $tsfHostProcesses = & $findHosts
    } while ($tsfHostProcesses.Count -eq 0 -and [DateTime]::UtcNow -lt $deadline)
  }
  if ($tsfHostProcesses.Count -eq 0) {
    throw "64-bit ctfmon.exe is not running in target interactive session $sessionId; TSF cannot be certified."
  }

  foreach ($hostProcess in $tsfHostProcesses) {
    Write-Host "[DIAG] Windows TSF host: PID=$($hostProcess.ProcessId), SessionId=$($hostProcess.SessionId), Image=$($hostProcess.ExecutablePath)"
  }

  $ctfmon32 = Join-Path $env:WINDIR "SysWOW64\ctfmon.exe"
  if (Test-Path -LiteralPath $ctfmon32) {
    $x86Hosts = @(Get-CimInstance -ClassName Win32_Process -Filter "Name='ctfmon.exe'" -ErrorAction Stop |
      Where-Object {
        $_.SessionId -eq $sessionId -and
        $_.ExecutablePath -and
        [string]::Equals(
          [IO.Path]::GetFullPath([string]$_.ExecutablePath),
          [IO.Path]::GetFullPath($ctfmon32),
          [StringComparison]::OrdinalIgnoreCase)
      })
    foreach ($hostProcess in $x86Hosts) {
      Write-Host "[DIAG] Windows TSF x86 host: PID=$($hostProcess.ProcessId), SessionId=$($hostProcess.SessionId), Image=$($hostProcess.ExecutablePath)"
    }
  }
}

function Write-TsfActivationDiagnostics(
  [uint32]$ProcessId,
  [string]$ApplicationName,
  [string]$ExpectedProfileGuid = $null
) {
  if ([string]::IsNullOrWhiteSpace($env:SUBORNO_TSF_DIAGNOSTICS)) {
    Write-Host "[DIAG] TSF activation trace path is not configured for $ApplicationName PID=$ProcessId."
    return
  }

  $processLines = @()
  if (Test-Path -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS) {
    $processLines = @(Get-Content -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS |
      Where-Object { $_ -match ("^pid=" + $ProcessId + "\s") })
  }

  $profileMatch = if ([string]::IsNullOrWhiteSpace($ExpectedProfileGuid)) {
    'profile=\{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E50[1-5]\}'
  } else {
    'profile=' + [regex]::Escape($ExpectedProfileGuid.ToUpperInvariant())
  }
  $activationLine = $processLines |
    Where-Object { $_ -match '\bActivateEx begin\b' } |
    Select-Object -First 1
  $profileActivationLine = $processLines |
    Where-Object {
      $_ -match '\bOnActivated profile enabled\b' -and
      $_ -match $profileMatch
    } |
    Select-Object -First 1

  if ($activationLine -and $profileActivationLine) {
    Write-Host "[DIAG] $ApplicationName PID=$ProcessId emitted its own expected TSF activation trace."
    Write-Host "[DIAG] $profileActivationLine"
    return
  }

  $expected = if ($ExpectedProfileGuid) { $ExpectedProfileGuid } else { "any registered Suborno profile" }
  Write-Host "[DIAG] $ApplicationName window PID=$ProcessId did not emit a matching in-process ActivateEx/OnActivated trace for $expected."
  if ($processLines.Count -gt 0) {
    Write-Host ("[DIAG] Target-process TSF trace: " + ($processLines -join " | "))
  } else {
    Write-Host "[DIAG] No target-process trace lines; this is diagnostic only. The required acceptance check is real keyboard input followed by exact Unicode readback."
  }
}
function Get-ActiveSubornoProfileGuid {
  $startInfo = New-Object System.Diagnostics.ProcessStartInfo
  $startInfo.FileName = $activator
  $startInfo.Arguments = "--query-active-suborno-profile"
  $startInfo.WorkingDirectory = [IO.Path]::GetDirectoryName($activator)
  $startInfo.UseShellExecute = $false
  $startInfo.CreateNoWindow = $true
  $startInfo.RedirectStandardOutput = $true
  $startInfo.RedirectStandardError = $true
  $queryProcess = [System.Diagnostics.Process]::Start($startInfo)
  if ($null -eq $queryProcess) {
    throw "Could not start the read-only Suborno active-profile query."
  }
  try {
    if (-not $queryProcess.WaitForExit(5000)) {
      try { $queryProcess.Kill() } catch {}
      throw "Read-only active-profile query exceeded its five-second deadline."
    }
    $stdout = $queryProcess.StandardOutput.ReadToEnd()
    $stderr = $queryProcess.StandardError.ReadToEnd()
    if ($queryProcess.ExitCode -ne 0) {
      throw "Read-only active-profile query failed (exit $($queryProcess.ExitCode)): $stderr $stdout"
    }
    if ($stdout -match '(?im)^ACTIVE_PROFILE=NONE\s*
function Type-Text($text) {
  [SubornoPhysicalKeyboard]::Chord(0x11,0x41)
  [SubornoPhysicalKeyboard]::Press(0x08)
  [SubornoPhysicalKeyboard]::Type($text,$hkl)
  Start-Sleep -Milliseconds 350
}

function Test-Notepad([object[]]$SelectedProfiles = $profiles, [switch]$KeepCurrentProfile) {
  $exe=Join-Path $env:WINDIR "System32\notepad.exe"
  if(!(Test-Path $exe)){throw "Notepad.exe is unavailable."}
  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Notepad: preparing profile $($p.Name) before launching the TSF client."
    $file=Join-Path $env:RUNNER_TEMP ("suborno-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $null=Start-Process -FilePath $exe -ArgumentList ([char]34 + $file + [char]34)
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "Notepad window not found for $leaf."}
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if (-not $KeepCurrentProfile) {
        Ensure-SubornoProfileSelected $p $window.MainWindowHandle "Notepad"
        if ($UseTopbar) { Activate-Profile $p }
        [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      }
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "Notepad"
      } else {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "Notepad" $p.Guid
      }
      Write-TopbarProgress "Notepad: $($p.Name) profile selected before app startup; sending real keys."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 200
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual=[IO.File]::ReadAllText($file)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "Notepad $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
      $report.Add("[PASS] Notepad .txt - $($p.Name) - $actual")
      Write-TopbarProgress "Notepad: PASS for $($p.Name); verified '$actual'."
      Write-Host "[PASS] Notepad .txt - $($p.Name)"
    } finally {
      Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
}

function WD([string]$base,[string]$method,[string]$path,$body=$null) {
  $params=@{Uri="$base$path";Method=$method;TimeoutSec=20;UseBasicParsing=$true}
  if($null -ne $body){$params.ContentType="application/json";$params.Body=($body|ConvertTo-Json -Depth 10 -Compress)}
  Invoke-RestMethod @params
}
function Test-Browser(
  [string]$browser,
  [string]$processName,
  [string]$driverPath,
  [string]$optionName,
  [int]$port,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!(Test-Path $driverPath)){throw "$browser driver not found: $driverPath"}
  Write-TopbarProgress "${browser}: starting WebDriver/browser session."
  $title="Suborno TSF Browser Typing Validation"
  $htmlPath=Join-Path $env:RUNNER_TEMP "suborno-browser-typing.html"
  $html=@"
<!doctype html><html><head><meta charset="utf-8"><title>$title</title></head><body>
<label for="tsf-input">Suborno TSF input</label><input id="tsf-input" aria-label="Suborno TSF input">
<label for="tsf-area">Suborno TSF textarea</label><textarea id="tsf-area" aria-label="Suborno TSF textarea"></textarea>
</body></html>
"@
  [IO.File]::WriteAllText($htmlPath,$html,[Text.UTF8Encoding]::new($false))
  $userData=Join-Path $env:RUNNER_TEMP ("suborno-"+$browser.ToLowerInvariant()+"-profile")
  New-Item -ItemType Directory -Path $userData -Force|Out-Null
  $driver=Start-Process -FilePath $driverPath -ArgumentList "--port=$port" -WindowStyle Hidden -PassThru
  $base="http://127.0.0.1:$port";$session=$null
  try {
    $until=[DateTime]::UtcNow.AddSeconds(25);$ready=$false
    do {try{$null=WD $base "GET" "/status";$ready=$true}catch{Start-Sleep -Milliseconds 250}}while(!$ready -and [DateTime]::UtcNow -lt $until)
    if(!$ready){throw "$browser WebDriver did not start."}
    $options=@{browserName=$browser}
    $options[$optionName]=@{args=@("--no-first-run","--no-default-browser-check","--disable-popup-blocking","--user-data-dir=$userData")}
    $created=WD $base "POST" "/session" @{capabilities=@{alwaysMatch=$options}}
    $session=$created.value.sessionId
    if(!$session){throw "$browser WebDriver did not create a session."}
    $null=WD $base "POST" "/session/$session/url" @{url=([Uri]::new($htmlPath)).AbsoluteUri}
    Start-Sleep -Seconds 2
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process -Name $processName -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$title*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "Visible $browser application window not found."}
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    Start-Sleep -Milliseconds 250

    foreach($p in $SelectedProfiles) {
      Write-TopbarProgress "${browser}: starting profile $($p.Name)."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 250
      $profileSelectedForThisLayout = $false

      foreach($field in @(@{Css="#tsf-input";Name="input";Id="tsf-input"},@{Css="#tsf-area";Name="textarea";Id="tsf-area"})) {
        Write-TopbarProgress "${browser}: preparing $($field.Name) for $($p.Name)."
        $found=WD $base "POST" "/session/$session/element" @{using="css selector";value=$field.Css}
        $element=$found.value.'element-6066-11e4-a52e-4f735466cecf'
        if(!$element){throw "$browser $($field.Name) element was not found."}
        $null=WD $base "POST" "/session/$session/element/$element/click" @{}

        # Ensure the intended editor has focus before physical keys are sent.
        # This avoids sending early English keys while Edge creates its TSF
        # edit context after an input/textarea focus transition.
        $focusDeadline=[DateTime]::UtcNow.AddSeconds(3)
        $activeElementId=""
        do {
          $focusResult=WD $base "POST" "/session/$session/execute/sync" @{
            script="return document.activeElement ? document.activeElement.id : '';"
            args=@()
          }
          $activeElementId=[string]$focusResult.value
          if($activeElementId -ne $field.Id){Start-Sleep -Milliseconds 50}
        } while($activeElementId -ne $field.Id -and [DateTime]::UtcNow -lt $focusDeadline)
        if($activeElementId -ne $field.Id) {
          throw "$browser $($field.Name) focus was not established; expected '$($field.Id)', got '$activeElementId'."
        }
        Start-Sleep -Milliseconds 400
        $focusResult=WD $base "POST" "/session/$session/execute/sync" @{
          script="return document.activeElement ? document.activeElement.id : '';"
          args=@()
        }
        $activeElementId=[string]$focusResult.value
        if($activeElementId -ne $field.Id) {
          throw "$browser $($field.Name) lost focus before physical typing; active element '$activeElementId'."
        }

        if (-not $profileSelectedForThisLayout -and -not $KeepCurrentProfile) {
          Ensure-SubornoProfileSelected $p $window.MainWindowHandle $browser
          if ($UseTopbar) { Activate-Profile $p }
          [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
          $null = WD $base "POST" "/session/$session/element/$element/click" @{}
          $focusDeadline = [DateTime]::UtcNow.AddSeconds(3)
          do {
            $focusResult = WD $base "POST" "/session/$session/execute/sync" @{
              script="return document.activeElement ? document.activeElement.id : '';"
              args=@()
            }
            $activeElementId = [string]$focusResult.value
            if ($activeElementId -ne $field.Id) { Start-Sleep -Milliseconds 50 }
          } while ($activeElementId -ne $field.Id -and [DateTime]::UtcNow -lt $focusDeadline)
          if ($activeElementId -ne $field.Id) {
            throw "$browser $($field.Name) did not regain focus after Windows input selection."
          }
          $profileSelectedForThisLayout = $true
        }

        $browserPid = [SubornoPhysicalKeyboard]::GetWindowProcessId($window.MainWindowHandle)
        if ($UseTopbar) {
          Write-TsfActivationDiagnostics $browserPid $browser
        } else {
          Write-TsfActivationDiagnostics $browserPid $browser $p.Guid
        }

        Type-Text $p.Input
        $result=WD $base "GET" "/session/$session/element/$element/property/value"
        $actual=[string]$result.value
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "$browser $($field.Name) $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
        $report.Add("[PASS] $browser $($field.Name) - $($p.Name) - $actual")
        Write-TopbarProgress "$browser $($field.Name): PASS for $($p.Name)."
        Write-Host "[PASS] $browser $($field.Name) - $($p.Name)"
      }
    }
  } finally {
    if($session){try{$null=WD $base "DELETE" "/session/$session"}catch{}}
    if($driver -and !$driver.HasExited){Stop-Process -Id $driver.Id -Force -ErrorAction SilentlyContinue}
    Get-Process -Name $processName -ErrorAction SilentlyContinue |
      Where-Object {$_.StartTime -gt (Get-Date).AddMinutes(-10)} |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
}

function Find-WordPadExe {
  $pf86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Windows NT\Accessories\wordpad.exe"),
    (Join-Path $pf86 "Windows NT\Accessories\wordpad.exe"),
    (Join-Path $env:WINDIR "write.exe")
  )
  foreach($path in $paths){if($path -and (Test-Path $path)){return $path}}
  $command=Get-Command wordpad.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  return $null
}
function Read-WordPadDocumentText([string]$path) {
  $reader = New-Object -TypeName System.Windows.Forms.RichTextBox
  try {
    $reader.LoadFile($path, [System.Windows.Forms.RichTextBoxStreamType]::RichText)
    return [string]$reader.Text
  } finally {
    $reader.Dispose()
  }
}

function Test-WordPad([string]$wordPadExe) {
  if(!$wordPadExe){
    $report.Add("[BLOCKED] WordPad - wordpad.exe is not installed on this Windows runner.")
    Write-Warning "BLOCKED: WordPad is not installed on this Windows runner."
    return "BLOCKED"
  }
  foreach($p in $profiles) {
    # Start WordPad first so its real editor thread has a TSF text store and
    # can select the required Bengali input language. Activate the Suborno
    # profile only after that target-thread language identity is established.
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-WordPad-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".rtf")
    $rtf="{\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}\f0\fs22 }"
    [IO.File]::WriteAllText($file,$rtf,[Text.Encoding]::ASCII)
    $leaf=[IO.Path]::GetFileName($file)
    $startedAt=Get-Date
    $startedProcess=Start-Process -FilePath $wordPadExe -ArgumentList ([char]34+$file+[char]34) -PassThru
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Sort-Object StartTime -Descending |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){
      $processDiagnostics=Get-Process -Name wordpad -ErrorAction SilentlyContinue |
        Select-Object Id,StartTime,MainWindowHandle,MainWindowTitle |
        Format-Table -AutoSize | Out-String
      throw "WordPad main window was not found for $leaf. Processes: $processDiagnostics"
    }
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      $editorHandle=[SubornoPhysicalKeyboard]::FocusTextEditor($window.MainWindowHandle)
      [SubornoPhysicalKeyboard]::ClickTextEditor($editorHandle)
      $editorClass = [SubornoPhysicalKeyboard]::GetWindowClassName($editorHandle)
      if ($editorClass -match 'RICHEDIT') {
        $editorStyle = [SubornoPhysicalKeyboard]::GetRichEditEditStyle($editorHandle)
        $tsfStyleEnabled = (($editorStyle -band 0x00010000) -ne 0)
        Write-Host ("[DIAG] WordPad editor class={0}; EM_GETEDITSTYLE=0x{1:X8}; SES_USECTF={2}." -f $editorClass,$editorStyle,[int]$tsfStyleEnabled)
      } else {
        Write-Host "[DIAG] WordPad editor class=$editorClass; Rich Edit TSF style query is not applicable."
      }

      # Request the input-language change on the focused Rich Edit child,
      # not the top-level frame. The receiving window belongs to WordPad's
      # GUI thread and is the actual TSF text-store target for this test.
      $requestedHkl = [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage($editorHandle)
      Start-Sleep -Milliseconds 250
      $targetPid=[SubornoPhysicalKeyboard]::GetWindowProcessId($editorHandle)
      $inputLanguageHkl=[SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      Write-Host ("[DIAG] WordPad {0}: requested bn-BD HKL=0x{1:X}; target-thread HKL before selecting Suborno=0x{2:X}." -f $p.Name,$requestedHkl.ToInt64(),$inputLanguageHkl.ToInt64())
      if ($inputLanguageHkl -ne $requestedHkl) {
        throw ("WordPad {0}: target editor thread did not accept the requested bn-BD input language; actual HKL=0x{1:X}, requested HKL=0x{2:X}." -f $p.Name,$inputLanguageHkl.ToInt64(),$requestedHkl.ToInt64())
      }

      # Now that the focused editor thread has LANGID 0x0845, ask TSF to
      # activate the registered Suborno profile for the desktop session.
      # Windows should apply that profile's registered US substitute HKL
      # (00000409) to the target thread and load the TIP in WordPad itself.
      Activate-Profile $p
      Write-TsfActivationDiagnostics ([uint32]$targetPid) "WordPad" $p.Guid
      # The selector process has exited; restore focus to WordPad's actual
      # text-store window before checking the substitute HKL or sending keys.
      $editorHandle = [SubornoPhysicalKeyboard]::FocusTextEditor($window.MainWindowHandle)
      [SubornoPhysicalKeyboard]::ClickTextEditor($editorHandle)

      # The TSF activation callback and Windows' substitute-HKL notification
      # are asynchronous. Verify the target GUI thread after the callback,
      # with a bounded wait rather than sampling the old HKL immediately.
      $substituteDeadline = [DateTime]::UtcNow.AddSeconds(5)
      $activeHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      while ($activeHkl -ne $hkl -and [DateTime]::UtcNow -lt $substituteDeadline) {
        Start-Sleep -Milliseconds 100
        $activeHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      }

      Write-Host "[DIAG] WordPad target editor PID=$targetPid; focused Rich Edit HWND=0x$($editorHandle.ToInt64().ToString('X'))."
      Write-Host ("[DIAG] WordPad {0}: target-thread HKL after Suborno profile activation=0x{1:X}; expected US substitute HKL=0x{2:X}" -f $p.Name,$activeHkl.ToInt64(),$hkl.ToInt64())
      if($activeHkl -ne $hkl) {
        throw ("WordPad {0}: target thread did not adopt the registered US substitute after TSF activation; actual HKL=0x{1:X}, expected HKL=0x{2:X}." -f $p.Name,$activeHkl.ToInt64(),$hkl.ToInt64())
      }
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual = Read-WordPadDocumentText $file
      $actualText = $actual.TrimEnd([char]13,[char]10,[char]7)
      if($actualText.TrimEnd() -cne $p.Expected.TrimEnd()){
        throw "WordPad $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actualText.TrimEnd())'."
      }
      $report.Add("[PASS] WordPad - $($p.Name) - $($actualText.TrimEnd())")
      Write-Host "[PASS] WordPad - $($p.Name)"

      if ($VerifyProfileRestoreAndFailureRecovery -and
          -not $script:ProfileRecoveryChecksCompleted -and
          $p.Name -eq $profiles[-1].Name) {
        # Run profile capture/restore and injected-failure recovery only after
        # all five real typing checks have completed. Those helper processes
        # initialize their own TSF language context, which can alter the
        # session-wide input language when they exit. Keep WordPad focused for
        # the recovery probes, but never let them contaminate typing assertions.
        Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-restore-active' -TimeoutSeconds 20 -Purpose "exact active Windows input profile capture/restore" | Out-Null
        $report.Add("[PASS] Exact active Windows input profile capture/restore with focused WordPad editor.")
        Write-Host "[PASS] Exact active Windows input profile capture/restore with focused WordPad editor."
        Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-failed-activation-recovery' -TimeoutSeconds 30 -Purpose "injected TSF activation-failure recovery" | Out-Null
        $report.Add("[PASS] Injected TSF activation-failure recovery with focused WordPad editor.")
        Write-Host "[PASS] Injected TSF activation-failure recovery with focused WordPad editor."
        $script:ProfileRecoveryChecksCompleted = $true
      }
    } finally {
      Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
  if($VerifyProfileRestoreAndFailureRecovery) {
    # This contract probe intentionally runs against a non-Bengali language.
    # Keep it after every real WordPad typing assertion so it cannot poison
    # the 0x0845 context required by the actual text-service E2E.
    Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-current-language-activation' -TimeoutSeconds 30 -Purpose "Borno Bengali profile activation with unchanged Windows input language" | Out-Null
    $report.Add("[PASS] Borno Bengali profile activation under the current Windows input language and exact rollback passed after WordPad typing.")
    Write-Host "[PASS] Borno mismatch-language contract and exact rollback verified after WordPad typing."
  }
  return "PASS"
}


function Find-VSCodeExe {
  $programFilesX86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Microsoft VS Code\Code.exe"),
    (Join-Path $programFilesX86 "Microsoft VS Code\Code.exe"),
    (Join-Path $env:LOCALAPPDATA "Programs\Microsoft VS Code\Code.exe")
  )
  foreach($path in $paths){if($path -and (Test-Path $path)){return $path}}
  $command=Get-Command code.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  return $null
}

function Read-TextFileWithTransientLockRetry(
  [string]$Path,
  [int]$TimeoutMilliseconds = 1000
) {
  $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMilliseconds)
  $lastIOException = $null
  while ([DateTime]::UtcNow -lt $deadline) {
    $stream = $null
    $reader = $null
    try {
      $stream = [IO.File]::Open(
        $Path,
        [IO.FileMode]::Open,
        [IO.FileAccess]::Read,
        ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
      )
      $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::UTF8, $true)
      return $reader.ReadToEnd()
    } catch [System.IO.IOException] {
      # VS Code can briefly hold the document while its save/replace completes.
      # Retry the read; do not treat a sharing violation as a typing success.
      $lastIOException = $_.Exception.Message
    } finally {
      if ($null -ne $reader) {
        $reader.Dispose()
      } elseif ($null -ne $stream) {
        $stream.Dispose()
      }
    }
    Start-Sleep -Milliseconds 100
  }
  if ($lastIOException) {
    throw "Could not read '$Path' after ${TimeoutMilliseconds}ms because another process kept it locked: $lastIOException"
  }
  throw "Could not read '$Path' within ${TimeoutMilliseconds}ms."
}

function Test-VSCode(
  [string]$CodeExe,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!$CodeExe){
    $report.Add("[BLOCKED] VS Code - Code.exe is not installed on this runner.")
    Write-Warning "BLOCKED: Visual Studio Code is not installed."
    return "BLOCKED"
  }

  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "VS Code: preparing profile $($p.Name) before launching Code.exe."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-VSCode-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $userData=Join-Path $env:RUNNER_TEMP ("suborno-vscode-"+[guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $userData -Force|Out-Null
    $startedAt=Get-Date
    $arguments='--disable-extensions --disable-updates --skip-welcome --user-data-dir="'+$userData+'" --new-window "'+$file+'"'
    $null=Start-Process -FilePath $CodeExe -ArgumentList $arguments
    $until=[DateTime]::UtcNow.AddSeconds(30);$window=$null
    do {
      $window=Get-Process -Name Code -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2) -and $_.MainWindowTitle -like "*$leaf*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 300}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "VS Code editor window was not found for $leaf."}

    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if ($UseTopbar -and -not $KeepCurrentProfile) { Activate-Profile $p }
      Write-TopbarProgress "VS Code: $($p.Name) profile selected before editor input; sending real keys."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 250
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "VS Code"
      } else {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "VS Code" $p.Guid
      }
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      $until=[DateTime]::UtcNow.AddSeconds(10);$actual=""
      $lastVscodeReadError = $null
      do {
        if(Test-Path -LiteralPath $file){
          try {
            $actual = Read-TextFileWithTransientLockRetry -Path $file -TimeoutMilliseconds 1000
            $lastVscodeReadError = $null
          } catch [System.IO.IOException] {
            # The outer bounded loop continues; persistent locking will produce
            # a clear diagnostic at the end of the existing 10-second deadline.
            $lastVscodeReadError = $_.Exception.Message
          }
        }
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while($actual.TrimEnd() -cne $p.Expected.TrimEnd() -and [DateTime]::UtcNow -lt $until)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){
        $readDiagnostic = if ($lastVscodeReadError) { " Last file-read error: $lastVscodeReadError" } else { "" }
        throw "VS Code $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'.$readDiagnostic"
      }
      $report.Add("[PASS] VS Code .txt - $($p.Name) - $actual")
      Write-TopbarProgress "VS Code: PASS for $($p.Name)."
      Write-Host "[PASS] VS Code .txt - $($p.Name)"
    } finally {
      Get-Process -Name Code -ErrorAction SilentlyContinue |
        Where-Object {$_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
  return "PASS"
}

function Find-WindowsTerminalExe {
  $command=Get-Command wt.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  $alias=Join-Path $env:LOCALAPPDATA "Microsoft\WindowsApps\wt.exe"
  if(Test-Path $alias){return $alias}
  $package=Get-AppxPackage -Name Microsoft.WindowsTerminal -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if($package -and $package.InstallLocation){
    $exe=Join-Path $package.InstallLocation "WindowsTerminal.exe"
    if(Test-Path $exe){return $exe}
  }
  return $null
}

function Format-TerminalUnicodeUnits([string]$value) {
  if($null -eq $value){return "<null>"}
  return (($value.ToCharArray() | ForEach-Object { "U+{0:X4}" -f [int]$_ }) -join " ")
}

function Test-WindowsTerminal(
  [string]$TerminalExe,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!$TerminalExe){
    $report.Add("[BLOCKED] Windows Terminal - wt.exe is not installed or registered for this user.")
    Write-Warning "BLOCKED: Windows Terminal is not installed for this user."
    return "BLOCKED"
  }

  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Windows Terminal: preparing profile $($p.Name) before launching a terminal window."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    if(Test-Path $file){Remove-Item -LiteralPath $file -Force}
    $consoleScript=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+[guid]::NewGuid().ToString("N")+".ps1")
    $scriptContent=@'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;

public static class SubornoTerminalUnicodeInput
{
    private const int StandardInputHandle = -10;

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr GetStdHandle(int standardHandle);

    [DllImport("kernel32.dll", EntryPoint = "ReadConsoleW", CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    private static extern bool ReadConsole(
        IntPtr consoleInput,
        StringBuilder buffer,
        uint charactersToRead,
        out uint charactersRead,
        IntPtr control);

    public static string ReadLine()
    {
        IntPtr input = GetStdHandle(StandardInputHandle);
        if (input == IntPtr.Zero || input == new IntPtr(-1))
            throw new InvalidOperationException("The Windows Terminal standard-input handle is invalid.");

        StringBuilder buffer = new StringBuilder(4096);
        uint charactersRead;
        if (!ReadConsole(input, buffer, (uint)buffer.Capacity, out charactersRead, IntPtr.Zero))
        {
            int error = Marshal.GetLastWin32Error();
            throw new InvalidOperationException("ReadConsoleW failed with Win32 error " + error + ".");
        }

        return buffer.ToString(0, (int)charactersRead).TrimEnd('\r', '\n');
    }
}
"@
$typedLine = [SubornoTerminalUnicodeInput]::ReadLine()
[IO.File]::WriteAllText($args[0], $typedLine, [Text.UTF8Encoding]::new($false))
'@
    [IO.File]::WriteAllText($consoleScript,$scriptContent,[Text.UTF8Encoding]::new($true))

    # Windows Terminal is single-instance: wt.exe commonly forwards a request
    # to an older WindowsTerminal.exe process. Snapshot existing HWNDs instead
    # of relying on process StartTime or a tab title being exposed in the titlebar.
    $existingWindowHandles=@{}
    foreach($existingHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
      $existingWindowHandles[[string]$existingHandle.ToInt64()]=$true
    }

    $arguments='-w new powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "'+$consoleScript+'" "'+$file+'"'
    $windowHandle=[IntPtr]::Zero
    $null=Start-Process -FilePath $TerminalExe -ArgumentList $arguments
    $until=[DateTime]::UtcNow.AddSeconds(30)
    do {
      foreach($candidateHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
        if(-not $existingWindowHandles.ContainsKey([string]$candidateHandle.ToInt64())){
          $windowHandle=$candidateHandle
          break
        }
      }
      if($windowHandle -eq [IntPtr]::Zero){Start-Sleep -Milliseconds 300}
    } while($windowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
    if($windowHandle -eq [IntPtr]::Zero){
      $visibleCount=([SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")).Count
      throw "Windows Terminal did not create a new top-level window for $($p.Name) within 30 seconds (visible Terminal windows: $visibleCount)."
    }

    try {
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage($windowHandle) | Out-Null
      if ($UseTopbar -and -not $KeepCurrentProfile) { Activate-Profile $p }
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      $terminalPid = [SubornoPhysicalKeyboard]::GetWindowProcessId($windowHandle)
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics $terminalPid "Windows Terminal"
      } else {
        Write-TsfActivationDiagnostics $terminalPid "Windows Terminal" $p.Guid
      }
      Write-TopbarProgress "Windows Terminal: $($p.Name) profile active with the registered US substitute; sending real keys."
      Start-Sleep -Seconds 3
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Press(0x0D)
      $until=[DateTime]::UtcNow.AddSeconds(15);$actual=$null
      do {
        if(Test-Path $file){$actual=[IO.File]::ReadAllText($file)}
        if($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while(($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()) -and [DateTime]::UtcNow -lt $until)
      if($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()){
        $actualText = if($null -eq $actual){"<null>"}else{$actual.TrimEnd()}
        $actualUnits = Format-TerminalUnicodeUnits $actualText
        $expectedUnits = Format-TerminalUnicodeUnits $p.Expected.TrimEnd()
        throw "Windows Terminal $($p.Name): expected '$($p.Expected.TrimEnd())' [$expectedUnits], got '$actualText' [$actualUnits]."
      }
      $report.Add("[PASS] Windows Terminal PowerShell input - $($p.Name) - $actual")
      Write-TopbarProgress "Windows Terminal: PASS for $($p.Name)."
      Write-Host "[PASS] Windows Terminal - $($p.Name)"
    } finally {
      [SubornoPhysicalKeyboard]::CloseWindow($windowHandle)
    }
  }
  return "PASS"
}

function Find-WordExe {
  $pf86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Microsoft Office\root\Office16\WINWORD.EXE"),
    (Join-Path $pf86 "Microsoft Office\root\Office16\WINWORD.EXE"),
    (Join-Path $env:ProgramFiles "Microsoft Office\Office16\WINWORD.EXE"),
    (Join-Path $pf86 "Microsoft Office\Office16\WINWORD.EXE")
  )
  foreach($p in $paths){if($p -and (Test-Path $p)){return $p}}
  $cmd=Get-Command winword.exe -ErrorAction SilentlyContinue
  if($cmd){return $cmd.Source}
  return $null
}
function Test-Word([string]$wordExe) {
  if(!$wordExe){
    $report.Add("[BLOCKED] Microsoft Word Desktop - WINWORD.EXE not installed on GitHub-hosted runner.")
    Write-Warning "BLOCKED: Microsoft Word Desktop is not installed on this runner."
    return "BLOCKED"
  }
  $word=$null
  try {
    $word=New-Object -ComObject Word.Application
    $word.Visible=$true;$word.DisplayAlerts=0
    foreach($p in $profiles) {
      $doc=$word.Documents.Add()
      $selection=$word.Selection
      $selection.SetRange(0,0)
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage([IntPtr]$word.ActiveWindow.Hwnd) | Out-Null
      Activate-Profile $p
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      $selection=$word.Selection
      $selection.SetRange(0,0)
      Start-Sleep -Milliseconds 200
      [SubornoPhysicalKeyboard]::Type($p.Input,$hkl)
      Start-Sleep -Milliseconds 400
      $actual=([string]$doc.Content.Text).TrimEnd([char]13,[char]7)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "Word $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
      $docx=Join-Path $env:RUNNER_TEMP ("Suborno-Word-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".docx")
      $doc.SaveAs2($docx,16)
      if(!(Test-Path $docx)){throw "Word failed to save $docx"}
      $report.Add("[PASS] Microsoft Word Desktop - $($p.Name) - saved .docx")
      Write-Host "[PASS] Microsoft Word Desktop - $($p.Name)"
      $doc.Close($false)
      [void][Runtime.InteropServices.Marshal]::ReleaseComObject($doc)
    }
    return "PASS"
  } finally {
    if($word){try{$word.Quit($false)}catch{};[void][Runtime.InteropServices.Marshal]::ReleaseComObject($word)}
    [GC]::Collect();[GC]::WaitForPendingFinalizers()
  }
}

try {
  Ensure-TsfSessionRuntime
  if($UseTopbar) {
    Write-TopbarProgress "Starting the fresh installed Top Bar application host."
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Write-TopbarProgress "Top Bar host is alive; beginning five-app physical click sequence."
  }
  if($UseTopbar) {
    # Avro must be first: this proves English/IME-disabled -> Top Bar Avro
    # activation works without a preceding Borno selection turning the IME on.
    $topbarProfiles = @(
      $profiles | Where-Object { $_.Name -eq "Avro Phonetic" }
    ) + @(
      $profiles | Where-Object { $_.Name -eq "Borno Phonetic" }
    )
    if($topbarProfiles.Count -ne 2 -or @($topbarProfiles | Where-Object { $_.Guid }).Count -ne 2) {
      throw "Top Bar E2E requires exactly the Borno Phonetic and Avro Phonetic profiles."
    }

    Write-TopbarProgress "App sequence 1/5: Notepad."
    Write-Host "[TOPBAR E2E] 1/5: real Top Bar click -> Notepad typing."
    Test-Notepad -SelectedProfiles $topbarProfiles
    $report.Add("[PASS] Top Bar Avro phrase regression: physical typing 'amar sonar bangla' produced the verified Bengali phrase in Notepad.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 2/5: Chrome."
    Write-Host "[TOPBAR E2E] 2/5: real Top Bar click -> Chrome input/textarea typing."
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9525 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 3/5: Edge."
    Write-Host "[TOPBAR E2E] 3/5: real Top Bar click -> Edge input/textarea typing."
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9526 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 4/5: VS Code."
    Write-Host "[TOPBAR E2E] 4/5: real Top Bar click -> VS Code TXT typing."
    $codeExe = Find-VSCodeExe
    if(-not $codeExe) { throw "VS Code Code.exe is unavailable for Top Bar E2E." }
    Test-VSCode -CodeExe $codeExe -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 5/5: Windows Terminal."
    Write-Host "[TOPBAR E2E] 5/5: real Top Bar click -> Windows Terminal PowerShell input."
    $terminalExe = Find-WindowsTerminalExe
    if(-not $terminalExe) { throw "Windows Terminal wt.exe is unavailable for Top Bar E2E." }
    $terminalStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles $topbarProfiles
    if($terminalStatus -ne "PASS") { throw "Windows Terminal Top Bar typing returned $terminalStatus." }
    $report.Add("[PASS] Top Bar click-to-real-typing completed through Notepad, Chrome, Edge, VS Code and Windows Terminal.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "All five applications and both layouts passed. Stopping Top Bar host."
    Stop-SubornoTopbarHost
    Write-TopbarProgress "Top Bar host cleanup completed."
    Write-Host "PASS: physical Top Bar click -> Borno/Avro -> verified Bengali Unicode typing in all five desktop applications."
    exit 0
  }

  if($OnlyWordPad) {
    $wordPadStatus=Test-WordPad (Find-WordPadExe)
    if($wordPadStatus -ne "PASS"){throw "WordPad is not available or its real-keyboard typing test did not pass."}
    $report.Add("WordPad: PASS")
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Stop-ActivationHost
    Stop-SubornoTopbarHost
    Write-Host "PASS: WordPad accepted real keyboard input for all selected Suborno layouts."
    exit 0
  }
  Test-Notepad
  Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9515
  Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9516

  $codeExe=Find-VSCodeExe
  $terminalExe=Find-WindowsTerminalExe
  $codeStatus=Test-VSCode -CodeExe $codeExe

  # Prove session-wide behavior with one Avro activation. The browser helpers
  # deliberately skip Activate-Profile in this sequence, just like Notepad/Code.
  $sessionStatus="FAIL"
  $sessionProfile=$profiles | Where-Object {$_.Name -eq "Avro Phonetic"} | Select-Object -First 1
  if(!$sessionProfile){throw "Avro profile is missing from the E2E profile table."}
  try {
    Activate-Profile $sessionProfile
    $sessionActivationCount = $script:ProfileActivationCount
    $sessionProfileGuid = $script:LastActivatedProfileGuid
    Test-Notepad -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-VSCode -CodeExe $codeExe -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9517 -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9518 -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    $terminalSessionStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    if($terminalSessionStatus -ne "PASS"){throw "Windows Terminal session-wide typing returned $terminalSessionStatus."}
    if($script:ProfileActivationCount -ne $sessionActivationCount){
      throw "The session test re-activated a TSF profile while switching applications (activation count changed from $sessionActivationCount to $script:ProfileActivationCount)."
    }
    if($script:LastActivatedProfileGuid -cne $sessionProfileGuid){
      throw "The session test changed the selected TSF profile GUID during application switching."
    }
    $sessionStatus="PASS"
    $report.Add("[PASS] One Avro activation retained across Notepad -> VS Code -> Chrome -> Edge -> Windows Terminal; profile activation count stayed $sessionActivationCount.")
  } catch {
    $report.Add("[FAIL] Session-wide cross-app layout retention: $($_.Exception.Message)")
    Write-Warning "Session-wide cross-app layout retention failed: $($_.Exception.Message)"
  }

  $terminalStatus="FAIL"
  try {
    $terminalStatus=Test-WindowsTerminal -TerminalExe $terminalExe
  } catch {
    $terminalStatus="FAIL"
    $report.Add("[FAIL] Windows Terminal five-layout typing: $($_.Exception.Message)")
    Write-Warning "Windows Terminal five-layout typing failed: $($_.Exception.Message)"
  }

  $wordPadStatus=Test-WordPad (Find-WordPadExe)
  $wordStatus=Test-Word (Find-WordExe)
  $report.Add("Notepad: PASS");$report.Add("Chrome: PASS");$report.Add("Edge: PASS");$report.Add("VS Code: $codeStatus");$report.Add("Windows Terminal: $terminalStatus");$report.Add("WordPad: $wordPadStatus");$report.Add("Word Desktop: $wordStatus")
  $report.Add("Session-wide layout after one activation: $sessionStatus")
  if($terminalStatus -eq "PASS" -and $sessionStatus -eq "PASS"){
    $report.Add("Overall: PASS - Notepad, Chrome, Edge, VS Code and Windows Terminal; session-wide layout retention PASS; Word Desktop: $wordStatus")
    Write-Host "PASS: Notepad, Chrome, Edge, VS Code and Windows Terminal typed successfully."
  } else {
    $report.Add("Overall: FAIL - Windows Terminal or cross-app session retention did not pass.")
  }
  if($terminalStatus -ne "PASS" -or $sessionStatus -ne "PASS"){
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    throw "Windows Terminal typing or session-wide cross-app layout retention failed."
  }
  if($wordStatus -ne "PASS"){Write-Warning "BLOCKED: Microsoft Word Desktop is unavailable; a runner with Office is required for that test."}
  if($UseTopbar) {
    $report.Add("[PASS] Top Bar click-to-real-typing completed through Notepad, Chrome, Edge, VS Code and Windows Terminal.")
  }
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
} catch {
  Stop-ActivationHost
  Stop-SubornoTopbarHost
  $report.Add("[FAIL] $($_.Exception.Message)")
  if($UseTopbar){Write-TopbarProgress "FAIL: $($_.Exception.Message)"}
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
  if ($env:SUBORNO_TSF_DIAGNOSTICS -and (Test-Path -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS)) {
    Write-Host "[DIAG] Suborno TSF activation/input event trace:"
    Get-Content -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS
  } else {
    Write-Host "[DIAG] No Suborno TSF activation trace was created at '$env:SUBORNO_TSF_DIAGNOSTICS'."
  }
  Write-Error $_
  exit 1
}

Stop-ActivationHost
Stop-SubornoTopbarHost
) { return $null }
    $guidMatch = [regex]::Match($stdout, '(?im)^ACTIVE_PROFILE_GUID=(\{[0-9A-F-]{36}\})\s*
function Type-Text($text) {
  [SubornoPhysicalKeyboard]::Chord(0x11,0x41)
  [SubornoPhysicalKeyboard]::Press(0x08)
  [SubornoPhysicalKeyboard]::Type($text,$hkl)
  Start-Sleep -Milliseconds 350
}

function Test-Notepad([object[]]$SelectedProfiles = $profiles, [switch]$KeepCurrentProfile) {
  $exe=Join-Path $env:WINDIR "System32\notepad.exe"
  if(!(Test-Path $exe)){throw "Notepad.exe is unavailable."}
  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Notepad: preparing profile $($p.Name) before launching the TSF client."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("suborno-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $null=Start-Process -FilePath $exe -ArgumentList ([char]34 + $file + [char]34)
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "Notepad window not found for $leaf."}
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if($UseTopbar -and -not $KeepCurrentProfile){Activate-Profile $p}
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "Notepad"
      } else {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "Notepad" $p.Guid
      }
      Write-TopbarProgress "Notepad: $($p.Name) profile selected before app startup; sending real keys."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 200
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual=[IO.File]::ReadAllText($file)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "Notepad $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
      $report.Add("[PASS] Notepad .txt - $($p.Name) - $actual")
      Write-TopbarProgress "Notepad: PASS for $($p.Name); verified '$actual'."
      Write-Host "[PASS] Notepad .txt - $($p.Name)"
    } finally {
      Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
}

function WD([string]$base,[string]$method,[string]$path,$body=$null) {
  $params=@{Uri="$base$path";Method=$method;TimeoutSec=20;UseBasicParsing=$true}
  if($null -ne $body){$params.ContentType="application/json";$params.Body=($body|ConvertTo-Json -Depth 10 -Compress)}
  Invoke-RestMethod @params
}
function Test-Browser(
  [string]$browser,
  [string]$processName,
  [string]$driverPath,
  [string]$optionName,
  [int]$port,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!(Test-Path $driverPath)){throw "$browser driver not found: $driverPath"}
  $profilePreactivatedBeforeBrowserLaunch = $false
  if (-not $KeepCurrentProfile -and -not $UseTopbar -and $SelectedProfiles.Count -gt 0) {
    Activate-Profile $SelectedProfiles[0]
    $profilePreactivatedBeforeBrowserLaunch = $true
  }
  Write-TopbarProgress "${browser}: starting WebDriver/browser session."
  $title="Suborno TSF Browser Typing Validation"
  $htmlPath=Join-Path $env:RUNNER_TEMP "suborno-browser-typing.html"
  $html=@"
<!doctype html><html><head><meta charset="utf-8"><title>$title</title></head><body>
<label for="tsf-input">Suborno TSF input</label><input id="tsf-input" aria-label="Suborno TSF input">
<label for="tsf-area">Suborno TSF textarea</label><textarea id="tsf-area" aria-label="Suborno TSF textarea"></textarea>
</body></html>
"@
  [IO.File]::WriteAllText($htmlPath,$html,[Text.UTF8Encoding]::new($false))
  $userData=Join-Path $env:RUNNER_TEMP ("suborno-"+$browser.ToLowerInvariant()+"-profile")
  New-Item -ItemType Directory -Path $userData -Force|Out-Null
  $driver=Start-Process -FilePath $driverPath -ArgumentList "--port=$port" -WindowStyle Hidden -PassThru
  $base="http://127.0.0.1:$port";$session=$null
  try {
    $until=[DateTime]::UtcNow.AddSeconds(25);$ready=$false
    do {try{$null=WD $base "GET" "/status";$ready=$true}catch{Start-Sleep -Milliseconds 250}}while(!$ready -and [DateTime]::UtcNow -lt $until)
    if(!$ready){throw "$browser WebDriver did not start."}
    $options=@{browserName=$browser}
    $options[$optionName]=@{args=@("--no-first-run","--no-default-browser-check","--disable-popup-blocking","--user-data-dir=$userData")}
    $created=WD $base "POST" "/session" @{capabilities=@{alwaysMatch=$options}}
    $session=$created.value.sessionId
    if(!$session){throw "$browser WebDriver did not create a session."}
    $null=WD $base "POST" "/session/$session/url" @{url=([Uri]::new($htmlPath)).AbsoluteUri}
    Start-Sleep -Seconds 2
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process -Name $processName -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$title*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "Visible $browser application window not found."}
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    Start-Sleep -Milliseconds 250

    foreach($p in $SelectedProfiles) {
      Write-TopbarProgress "${browser}: starting profile $($p.Name)."
      $isInitialProfileAlreadyActive = $profilePreactivatedBeforeBrowserLaunch -and
        $SelectedProfiles.Count -gt 0 -and $p.Guid -ceq $SelectedProfiles[0].Guid
      if (-not $KeepCurrentProfile -and -not $isInitialProfileAlreadyActive) { Activate-Profile $p }

      # TSF activation can move the foreground to the helper process. Restore
      # the real browser window before preparing its editor for physical input.
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 250

      foreach($field in @(@{Css="#tsf-input";Name="input";Id="tsf-input"},@{Css="#tsf-area";Name="textarea";Id="tsf-area"})) {
        Write-TopbarProgress "${browser}: preparing $($field.Name) for $($p.Name)."
        $found=WD $base "POST" "/session/$session/element" @{using="css selector";value=$field.Css}
        $element=$found.value.'element-6066-11e4-a52e-4f735466cecf'
        if(!$element){throw "$browser $($field.Name) element was not found."}
        $null=WD $base "POST" "/session/$session/element/$element/click" @{}

        # Ensure the intended editor has focus before physical keys are sent.
        # This avoids sending early English keys while Edge creates its TSF
        # edit context after an input/textarea focus transition.
        $focusDeadline=[DateTime]::UtcNow.AddSeconds(3)
        $activeElementId=""
        do {
          $focusResult=WD $base "POST" "/session/$session/execute/sync" @{
            script="return document.activeElement ? document.activeElement.id : '';"
            args=@()
          }
          $activeElementId=[string]$focusResult.value
          if($activeElementId -ne $field.Id){Start-Sleep -Milliseconds 50}
        } while($activeElementId -ne $field.Id -and [DateTime]::UtcNow -lt $focusDeadline)
        if($activeElementId -ne $field.Id) {
          throw "$browser $($field.Name) focus was not established; expected '$($field.Id)', got '$activeElementId'."
        }
        Start-Sleep -Milliseconds 400
        $focusResult=WD $base "POST" "/session/$session/execute/sync" @{
          script="return document.activeElement ? document.activeElement.id : '';"
          args=@()
        }
        $activeElementId=[string]$focusResult.value
        if($activeElementId -ne $field.Id) {
          throw "$browser $($field.Name) lost focus before physical typing; active element '$activeElementId'."
        }

        $browserPid = [SubornoPhysicalKeyboard]::GetWindowProcessId($window.MainWindowHandle)
        if ($UseTopbar) {
          Write-TsfActivationDiagnostics $browserPid $browser
        } else {
          Write-TsfActivationDiagnostics $browserPid $browser $p.Guid
        }

        Type-Text $p.Input
        $result=WD $base "GET" "/session/$session/element/$element/property/value"
        $actual=[string]$result.value
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "$browser $($field.Name) $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
        $report.Add("[PASS] $browser $($field.Name) - $($p.Name) - $actual")
        Write-TopbarProgress "$browser $($field.Name): PASS for $($p.Name)."
        Write-Host "[PASS] $browser $($field.Name) - $($p.Name)"
      }
    }
  } finally {
    if($session){try{$null=WD $base "DELETE" "/session/$session"}catch{}}
    if($driver -and !$driver.HasExited){Stop-Process -Id $driver.Id -Force -ErrorAction SilentlyContinue}
    Get-Process -Name $processName -ErrorAction SilentlyContinue |
      Where-Object {$_.StartTime -gt (Get-Date).AddMinutes(-10)} |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
}

function Find-WordPadExe {
  $pf86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Windows NT\Accessories\wordpad.exe"),
    (Join-Path $pf86 "Windows NT\Accessories\wordpad.exe"),
    (Join-Path $env:WINDIR "write.exe")
  )
  foreach($path in $paths){if($path -and (Test-Path $path)){return $path}}
  $command=Get-Command wordpad.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  return $null
}
function Read-WordPadDocumentText([string]$path) {
  $reader = New-Object -TypeName System.Windows.Forms.RichTextBox
  try {
    $reader.LoadFile($path, [System.Windows.Forms.RichTextBoxStreamType]::RichText)
    return [string]$reader.Text
  } finally {
    $reader.Dispose()
  }
}

function Test-WordPad([string]$wordPadExe) {
  if(!$wordPadExe){
    $report.Add("[BLOCKED] WordPad - wordpad.exe is not installed on this Windows runner.")
    Write-Warning "BLOCKED: WordPad is not installed on this Windows runner."
    return "BLOCKED"
  }
  foreach($p in $profiles) {
    # Start WordPad first so its real editor thread has a TSF text store and
    # can select the required Bengali input language. Activate the Suborno
    # profile only after that target-thread language identity is established.
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-WordPad-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".rtf")
    $rtf="{\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}\f0\fs22 }"
    [IO.File]::WriteAllText($file,$rtf,[Text.Encoding]::ASCII)
    $leaf=[IO.Path]::GetFileName($file)
    $startedAt=Get-Date
    $startedProcess=Start-Process -FilePath $wordPadExe -ArgumentList ([char]34+$file+[char]34) -PassThru
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Sort-Object StartTime -Descending |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){
      $processDiagnostics=Get-Process -Name wordpad -ErrorAction SilentlyContinue |
        Select-Object Id,StartTime,MainWindowHandle,MainWindowTitle |
        Format-Table -AutoSize | Out-String
      throw "WordPad main window was not found for $leaf. Processes: $processDiagnostics"
    }
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      $editorHandle=[SubornoPhysicalKeyboard]::FocusTextEditor($window.MainWindowHandle)
      [SubornoPhysicalKeyboard]::ClickTextEditor($editorHandle)
      $editorClass = [SubornoPhysicalKeyboard]::GetWindowClassName($editorHandle)
      if ($editorClass -match 'RICHEDIT') {
        $editorStyle = [SubornoPhysicalKeyboard]::GetRichEditEditStyle($editorHandle)
        $tsfStyleEnabled = (($editorStyle -band 0x00010000) -ne 0)
        Write-Host ("[DIAG] WordPad editor class={0}; EM_GETEDITSTYLE=0x{1:X8}; SES_USECTF={2}." -f $editorClass,$editorStyle,[int]$tsfStyleEnabled)
      } else {
        Write-Host "[DIAG] WordPad editor class=$editorClass; Rich Edit TSF style query is not applicable."
      }

      # Request the input-language change on the focused Rich Edit child,
      # not the top-level frame. The receiving window belongs to WordPad's
      # GUI thread and is the actual TSF text-store target for this test.
      $requestedHkl = [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage($editorHandle)
      Start-Sleep -Milliseconds 250
      $targetPid=[SubornoPhysicalKeyboard]::GetWindowProcessId($editorHandle)
      $inputLanguageHkl=[SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      Write-Host ("[DIAG] WordPad {0}: requested bn-BD HKL=0x{1:X}; target-thread HKL before selecting Suborno=0x{2:X}." -f $p.Name,$requestedHkl.ToInt64(),$inputLanguageHkl.ToInt64())
      if ($inputLanguageHkl -ne $requestedHkl) {
        throw ("WordPad {0}: target editor thread did not accept the requested bn-BD input language; actual HKL=0x{1:X}, requested HKL=0x{2:X}." -f $p.Name,$inputLanguageHkl.ToInt64(),$requestedHkl.ToInt64())
      }

      # Now that the focused editor thread has LANGID 0x0845, ask TSF to
      # activate the registered Suborno profile for the desktop session.
      # Windows should apply that profile's registered US substitute HKL
      # (00000409) to the target thread and load the TIP in WordPad itself.
      Activate-Profile $p
      Write-TsfActivationDiagnostics ([uint32]$targetPid) "WordPad" $p.Guid
      # The selector process has exited; restore focus to WordPad's actual
      # text-store window before checking the substitute HKL or sending keys.
      $editorHandle = [SubornoPhysicalKeyboard]::FocusTextEditor($window.MainWindowHandle)
      [SubornoPhysicalKeyboard]::ClickTextEditor($editorHandle)

      # The TSF activation callback and Windows' substitute-HKL notification
      # are asynchronous. Verify the target GUI thread after the callback,
      # with a bounded wait rather than sampling the old HKL immediately.
      $substituteDeadline = [DateTime]::UtcNow.AddSeconds(5)
      $activeHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      while ($activeHkl -ne $hkl -and [DateTime]::UtcNow -lt $substituteDeadline) {
        Start-Sleep -Milliseconds 100
        $activeHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      }

      Write-Host "[DIAG] WordPad target editor PID=$targetPid; focused Rich Edit HWND=0x$($editorHandle.ToInt64().ToString('X'))."
      Write-Host ("[DIAG] WordPad {0}: target-thread HKL after Suborno profile activation=0x{1:X}; expected US substitute HKL=0x{2:X}" -f $p.Name,$activeHkl.ToInt64(),$hkl.ToInt64())
      if($activeHkl -ne $hkl) {
        throw ("WordPad {0}: target thread did not adopt the registered US substitute after TSF activation; actual HKL=0x{1:X}, expected HKL=0x{2:X}." -f $p.Name,$activeHkl.ToInt64(),$hkl.ToInt64())
      }
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual = Read-WordPadDocumentText $file
      $actualText = $actual.TrimEnd([char]13,[char]10,[char]7)
      if($actualText.TrimEnd() -cne $p.Expected.TrimEnd()){
        throw "WordPad $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actualText.TrimEnd())'."
      }
      $report.Add("[PASS] WordPad - $($p.Name) - $($actualText.TrimEnd())")
      Write-Host "[PASS] WordPad - $($p.Name)"

      if ($VerifyProfileRestoreAndFailureRecovery -and
          -not $script:ProfileRecoveryChecksCompleted -and
          $p.Name -eq $profiles[-1].Name) {
        # Run profile capture/restore and injected-failure recovery only after
        # all five real typing checks have completed. Those helper processes
        # initialize their own TSF language context, which can alter the
        # session-wide input language when they exit. Keep WordPad focused for
        # the recovery probes, but never let them contaminate typing assertions.
        Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-restore-active' -TimeoutSeconds 20 -Purpose "exact active Windows input profile capture/restore" | Out-Null
        $report.Add("[PASS] Exact active Windows input profile capture/restore with focused WordPad editor.")
        Write-Host "[PASS] Exact active Windows input profile capture/restore with focused WordPad editor."
        Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-failed-activation-recovery' -TimeoutSeconds 30 -Purpose "injected TSF activation-failure recovery" | Out-Null
        $report.Add("[PASS] Injected TSF activation-failure recovery with focused WordPad editor.")
        Write-Host "[PASS] Injected TSF activation-failure recovery with focused WordPad editor."
        $script:ProfileRecoveryChecksCompleted = $true
      }
    } finally {
      Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
  if($VerifyProfileRestoreAndFailureRecovery) {
    # This contract probe intentionally runs against a non-Bengali language.
    # Keep it after every real WordPad typing assertion so it cannot poison
    # the 0x0845 context required by the actual text-service E2E.
    Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-current-language-activation' -TimeoutSeconds 30 -Purpose "Borno Bengali profile activation with unchanged Windows input language" | Out-Null
    $report.Add("[PASS] Borno Bengali profile activation under the current Windows input language and exact rollback passed after WordPad typing.")
    Write-Host "[PASS] Borno mismatch-language contract and exact rollback verified after WordPad typing."
  }
  return "PASS"
}


function Find-VSCodeExe {
  $programFilesX86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Microsoft VS Code\Code.exe"),
    (Join-Path $programFilesX86 "Microsoft VS Code\Code.exe"),
    (Join-Path $env:LOCALAPPDATA "Programs\Microsoft VS Code\Code.exe")
  )
  foreach($path in $paths){if($path -and (Test-Path $path)){return $path}}
  $command=Get-Command code.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  return $null
}

function Read-TextFileWithTransientLockRetry(
  [string]$Path,
  [int]$TimeoutMilliseconds = 1000
) {
  $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMilliseconds)
  $lastIOException = $null
  while ([DateTime]::UtcNow -lt $deadline) {
    $stream = $null
    $reader = $null
    try {
      $stream = [IO.File]::Open(
        $Path,
        [IO.FileMode]::Open,
        [IO.FileAccess]::Read,
        ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
      )
      $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::UTF8, $true)
      return $reader.ReadToEnd()
    } catch [System.IO.IOException] {
      # VS Code can briefly hold the document while its save/replace completes.
      # Retry the read; do not treat a sharing violation as a typing success.
      $lastIOException = $_.Exception.Message
    } finally {
      if ($null -ne $reader) {
        $reader.Dispose()
      } elseif ($null -ne $stream) {
        $stream.Dispose()
      }
    }
    Start-Sleep -Milliseconds 100
  }
  if ($lastIOException) {
    throw "Could not read '$Path' after ${TimeoutMilliseconds}ms because another process kept it locked: $lastIOException"
  }
  throw "Could not read '$Path' within ${TimeoutMilliseconds}ms."
}

function Test-VSCode(
  [string]$CodeExe,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!$CodeExe){
    $report.Add("[BLOCKED] VS Code - Code.exe is not installed on this runner.")
    Write-Warning "BLOCKED: Visual Studio Code is not installed."
    return "BLOCKED"
  }

  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "VS Code: preparing profile $($p.Name) before launching Code.exe."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-VSCode-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $userData=Join-Path $env:RUNNER_TEMP ("suborno-vscode-"+[guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $userData -Force|Out-Null
    $startedAt=Get-Date
    $arguments='--disable-extensions --disable-updates --skip-welcome --user-data-dir="'+$userData+'" --new-window "'+$file+'"'
    $null=Start-Process -FilePath $CodeExe -ArgumentList $arguments
    $until=[DateTime]::UtcNow.AddSeconds(30);$window=$null
    do {
      $window=Get-Process -Name Code -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2) -and $_.MainWindowTitle -like "*$leaf*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 300}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "VS Code editor window was not found for $leaf."}

    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if ($UseTopbar -and -not $KeepCurrentProfile) { Activate-Profile $p }
      Write-TopbarProgress "VS Code: $($p.Name) profile selected before editor input; sending real keys."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 250
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "VS Code"
      } else {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "VS Code" $p.Guid
      }
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      $until=[DateTime]::UtcNow.AddSeconds(10);$actual=""
      $lastVscodeReadError = $null
      do {
        if(Test-Path -LiteralPath $file){
          try {
            $actual = Read-TextFileWithTransientLockRetry -Path $file -TimeoutMilliseconds 1000
            $lastVscodeReadError = $null
          } catch [System.IO.IOException] {
            # The outer bounded loop continues; persistent locking will produce
            # a clear diagnostic at the end of the existing 10-second deadline.
            $lastVscodeReadError = $_.Exception.Message
          }
        }
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while($actual.TrimEnd() -cne $p.Expected.TrimEnd() -and [DateTime]::UtcNow -lt $until)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){
        $readDiagnostic = if ($lastVscodeReadError) { " Last file-read error: $lastVscodeReadError" } else { "" }
        throw "VS Code $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'.$readDiagnostic"
      }
      $report.Add("[PASS] VS Code .txt - $($p.Name) - $actual")
      Write-TopbarProgress "VS Code: PASS for $($p.Name)."
      Write-Host "[PASS] VS Code .txt - $($p.Name)"
    } finally {
      Get-Process -Name Code -ErrorAction SilentlyContinue |
        Where-Object {$_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
  return "PASS"
}

function Find-WindowsTerminalExe {
  $command=Get-Command wt.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  $alias=Join-Path $env:LOCALAPPDATA "Microsoft\WindowsApps\wt.exe"
  if(Test-Path $alias){return $alias}
  $package=Get-AppxPackage -Name Microsoft.WindowsTerminal -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if($package -and $package.InstallLocation){
    $exe=Join-Path $package.InstallLocation "WindowsTerminal.exe"
    if(Test-Path $exe){return $exe}
  }
  return $null
}

function Format-TerminalUnicodeUnits([string]$value) {
  if($null -eq $value){return "<null>"}
  return (($value.ToCharArray() | ForEach-Object { "U+{0:X4}" -f [int]$_ }) -join " ")
}

function Test-WindowsTerminal(
  [string]$TerminalExe,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!$TerminalExe){
    $report.Add("[BLOCKED] Windows Terminal - wt.exe is not installed or registered for this user.")
    Write-Warning "BLOCKED: Windows Terminal is not installed for this user."
    return "BLOCKED"
  }

  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Windows Terminal: preparing profile $($p.Name) before launching a terminal window."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    if(Test-Path $file){Remove-Item -LiteralPath $file -Force}
    $consoleScript=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+[guid]::NewGuid().ToString("N")+".ps1")
    $scriptContent=@'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;

public static class SubornoTerminalUnicodeInput
{
    private const int StandardInputHandle = -10;

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr GetStdHandle(int standardHandle);

    [DllImport("kernel32.dll", EntryPoint = "ReadConsoleW", CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    private static extern bool ReadConsole(
        IntPtr consoleInput,
        StringBuilder buffer,
        uint charactersToRead,
        out uint charactersRead,
        IntPtr control);

    public static string ReadLine()
    {
        IntPtr input = GetStdHandle(StandardInputHandle);
        if (input == IntPtr.Zero || input == new IntPtr(-1))
            throw new InvalidOperationException("The Windows Terminal standard-input handle is invalid.");

        StringBuilder buffer = new StringBuilder(4096);
        uint charactersRead;
        if (!ReadConsole(input, buffer, (uint)buffer.Capacity, out charactersRead, IntPtr.Zero))
        {
            int error = Marshal.GetLastWin32Error();
            throw new InvalidOperationException("ReadConsoleW failed with Win32 error " + error + ".");
        }

        return buffer.ToString(0, (int)charactersRead).TrimEnd('\r', '\n');
    }
}
"@
$typedLine = [SubornoTerminalUnicodeInput]::ReadLine()
[IO.File]::WriteAllText($args[0], $typedLine, [Text.UTF8Encoding]::new($false))
'@
    [IO.File]::WriteAllText($consoleScript,$scriptContent,[Text.UTF8Encoding]::new($true))

    # Windows Terminal is single-instance: wt.exe commonly forwards a request
    # to an older WindowsTerminal.exe process. Snapshot existing HWNDs instead
    # of relying on process StartTime or a tab title being exposed in the titlebar.
    $existingWindowHandles=@{}
    foreach($existingHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
      $existingWindowHandles[[string]$existingHandle.ToInt64()]=$true
    }

    $arguments='-w new powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "'+$consoleScript+'" "'+$file+'"'
    $windowHandle=[IntPtr]::Zero
    $null=Start-Process -FilePath $TerminalExe -ArgumentList $arguments
    $until=[DateTime]::UtcNow.AddSeconds(30)
    do {
      foreach($candidateHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
        if(-not $existingWindowHandles.ContainsKey([string]$candidateHandle.ToInt64())){
          $windowHandle=$candidateHandle
          break
        }
      }
      if($windowHandle -eq [IntPtr]::Zero){Start-Sleep -Milliseconds 300}
    } while($windowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
    if($windowHandle -eq [IntPtr]::Zero){
      $visibleCount=([SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")).Count
      throw "Windows Terminal did not create a new top-level window for $($p.Name) within 30 seconds (visible Terminal windows: $visibleCount)."
    }

    try {
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage($windowHandle) | Out-Null
      if ($UseTopbar -and -not $KeepCurrentProfile) { Activate-Profile $p }
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      $terminalPid = [SubornoPhysicalKeyboard]::GetWindowProcessId($windowHandle)
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics $terminalPid "Windows Terminal"
      } else {
        Write-TsfActivationDiagnostics $terminalPid "Windows Terminal" $p.Guid
      }
      Write-TopbarProgress "Windows Terminal: $($p.Name) profile active with the registered US substitute; sending real keys."
      Start-Sleep -Seconds 3
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Press(0x0D)
      $until=[DateTime]::UtcNow.AddSeconds(15);$actual=$null
      do {
        if(Test-Path $file){$actual=[IO.File]::ReadAllText($file)}
        if($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while(($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()) -and [DateTime]::UtcNow -lt $until)
      if($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()){
        $actualText = if($null -eq $actual){"<null>"}else{$actual.TrimEnd()}
        $actualUnits = Format-TerminalUnicodeUnits $actualText
        $expectedUnits = Format-TerminalUnicodeUnits $p.Expected.TrimEnd()
        throw "Windows Terminal $($p.Name): expected '$($p.Expected.TrimEnd())' [$expectedUnits], got '$actualText' [$actualUnits]."
      }
      $report.Add("[PASS] Windows Terminal PowerShell input - $($p.Name) - $actual")
      Write-TopbarProgress "Windows Terminal: PASS for $($p.Name)."
      Write-Host "[PASS] Windows Terminal - $($p.Name)"
    } finally {
      [SubornoPhysicalKeyboard]::CloseWindow($windowHandle)
    }
  }
  return "PASS"
}

function Find-WordExe {
  $pf86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Microsoft Office\root\Office16\WINWORD.EXE"),
    (Join-Path $pf86 "Microsoft Office\root\Office16\WINWORD.EXE"),
    (Join-Path $env:ProgramFiles "Microsoft Office\Office16\WINWORD.EXE"),
    (Join-Path $pf86 "Microsoft Office\Office16\WINWORD.EXE")
  )
  foreach($p in $paths){if($p -and (Test-Path $p)){return $p}}
  $cmd=Get-Command winword.exe -ErrorAction SilentlyContinue
  if($cmd){return $cmd.Source}
  return $null
}
function Test-Word([string]$wordExe) {
  if(!$wordExe){
    $report.Add("[BLOCKED] Microsoft Word Desktop - WINWORD.EXE not installed on GitHub-hosted runner.")
    Write-Warning "BLOCKED: Microsoft Word Desktop is not installed on this runner."
    return "BLOCKED"
  }
  $word=$null
  try {
    $word=New-Object -ComObject Word.Application
    $word.Visible=$true;$word.DisplayAlerts=0
    foreach($p in $profiles) {
      $doc=$word.Documents.Add()
      $selection=$word.Selection
      $selection.SetRange(0,0)
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage([IntPtr]$word.ActiveWindow.Hwnd) | Out-Null
      Activate-Profile $p
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      $selection=$word.Selection
      $selection.SetRange(0,0)
      Start-Sleep -Milliseconds 200
      [SubornoPhysicalKeyboard]::Type($p.Input,$hkl)
      Start-Sleep -Milliseconds 400
      $actual=([string]$doc.Content.Text).TrimEnd([char]13,[char]7)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "Word $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
      $docx=Join-Path $env:RUNNER_TEMP ("Suborno-Word-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".docx")
      $doc.SaveAs2($docx,16)
      if(!(Test-Path $docx)){throw "Word failed to save $docx"}
      $report.Add("[PASS] Microsoft Word Desktop - $($p.Name) - saved .docx")
      Write-Host "[PASS] Microsoft Word Desktop - $($p.Name)"
      $doc.Close($false)
      [void][Runtime.InteropServices.Marshal]::ReleaseComObject($doc)
    }
    return "PASS"
  } finally {
    if($word){try{$word.Quit($false)}catch{};[void][Runtime.InteropServices.Marshal]::ReleaseComObject($word)}
    [GC]::Collect();[GC]::WaitForPendingFinalizers()
  }
}

try {
  Ensure-TsfSessionRuntime
  if($UseTopbar) {
    Write-TopbarProgress "Starting the fresh installed Top Bar application host."
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Write-TopbarProgress "Top Bar host is alive; beginning five-app physical click sequence."
  }
  if($UseTopbar) {
    # Avro must be first: this proves English/IME-disabled -> Top Bar Avro
    # activation works without a preceding Borno selection turning the IME on.
    $topbarProfiles = @(
      $profiles | Where-Object { $_.Name -eq "Avro Phonetic" }
    ) + @(
      $profiles | Where-Object { $_.Name -eq "Borno Phonetic" }
    )
    if($topbarProfiles.Count -ne 2 -or @($topbarProfiles | Where-Object { $_.Guid }).Count -ne 2) {
      throw "Top Bar E2E requires exactly the Borno Phonetic and Avro Phonetic profiles."
    }

    Write-TopbarProgress "App sequence 1/5: Notepad."
    Write-Host "[TOPBAR E2E] 1/5: real Top Bar click -> Notepad typing."
    Test-Notepad -SelectedProfiles $topbarProfiles
    $report.Add("[PASS] Top Bar Avro phrase regression: physical typing 'amar sonar bangla' produced the verified Bengali phrase in Notepad.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 2/5: Chrome."
    Write-Host "[TOPBAR E2E] 2/5: real Top Bar click -> Chrome input/textarea typing."
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9525 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 3/5: Edge."
    Write-Host "[TOPBAR E2E] 3/5: real Top Bar click -> Edge input/textarea typing."
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9526 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 4/5: VS Code."
    Write-Host "[TOPBAR E2E] 4/5: real Top Bar click -> VS Code TXT typing."
    $codeExe = Find-VSCodeExe
    if(-not $codeExe) { throw "VS Code Code.exe is unavailable for Top Bar E2E." }
    Test-VSCode -CodeExe $codeExe -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 5/5: Windows Terminal."
    Write-Host "[TOPBAR E2E] 5/5: real Top Bar click -> Windows Terminal PowerShell input."
    $terminalExe = Find-WindowsTerminalExe
    if(-not $terminalExe) { throw "Windows Terminal wt.exe is unavailable for Top Bar E2E." }
    $terminalStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles $topbarProfiles
    if($terminalStatus -ne "PASS") { throw "Windows Terminal Top Bar typing returned $terminalStatus." }
    $report.Add("[PASS] Top Bar click-to-real-typing completed through Notepad, Chrome, Edge, VS Code and Windows Terminal.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "All five applications and both layouts passed. Stopping Top Bar host."
    Stop-SubornoTopbarHost
    Write-TopbarProgress "Top Bar host cleanup completed."
    Write-Host "PASS: physical Top Bar click -> Borno/Avro -> verified Bengali Unicode typing in all five desktop applications."
    exit 0
  }

  if($OnlyWordPad) {
    $wordPadStatus=Test-WordPad (Find-WordPadExe)
    if($wordPadStatus -ne "PASS"){throw "WordPad is not available or its real-keyboard typing test did not pass."}
    $report.Add("WordPad: PASS")
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Stop-ActivationHost
    Stop-SubornoTopbarHost
    Write-Host "PASS: WordPad accepted real keyboard input for all selected Suborno layouts."
    exit 0
  }
  Test-Notepad
  Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9515
  Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9516

  $codeExe=Find-VSCodeExe
  $terminalExe=Find-WindowsTerminalExe
  $codeStatus=Test-VSCode -CodeExe $codeExe

  # Prove session-wide behavior with one Avro activation. The browser helpers
  # deliberately skip Activate-Profile in this sequence, just like Notepad/Code.
  $sessionStatus="FAIL"
  $sessionProfile=$profiles | Where-Object {$_.Name -eq "Avro Phonetic"} | Select-Object -First 1
  if(!$sessionProfile){throw "Avro profile is missing from the E2E profile table."}
  try {
    Activate-Profile $sessionProfile
    $sessionActivationCount = $script:ProfileActivationCount
    $sessionProfileGuid = $script:LastActivatedProfileGuid
    Test-Notepad -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-VSCode -CodeExe $codeExe -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9517 -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9518 -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    $terminalSessionStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    if($terminalSessionStatus -ne "PASS"){throw "Windows Terminal session-wide typing returned $terminalSessionStatus."}
    if($script:ProfileActivationCount -ne $sessionActivationCount){
      throw "The session test re-activated a TSF profile while switching applications (activation count changed from $sessionActivationCount to $script:ProfileActivationCount)."
    }
    if($script:LastActivatedProfileGuid -cne $sessionProfileGuid){
      throw "The session test changed the selected TSF profile GUID during application switching."
    }
    $sessionStatus="PASS"
    $report.Add("[PASS] One Avro activation retained across Notepad -> VS Code -> Chrome -> Edge -> Windows Terminal; profile activation count stayed $sessionActivationCount.")
  } catch {
    $report.Add("[FAIL] Session-wide cross-app layout retention: $($_.Exception.Message)")
    Write-Warning "Session-wide cross-app layout retention failed: $($_.Exception.Message)"
  }

  $terminalStatus="FAIL"
  try {
    $terminalStatus=Test-WindowsTerminal -TerminalExe $terminalExe
  } catch {
    $terminalStatus="FAIL"
    $report.Add("[FAIL] Windows Terminal five-layout typing: $($_.Exception.Message)")
    Write-Warning "Windows Terminal five-layout typing failed: $($_.Exception.Message)"
  }

  $wordPadStatus=Test-WordPad (Find-WordPadExe)
  $wordStatus=Test-Word (Find-WordExe)
  $report.Add("Notepad: PASS");$report.Add("Chrome: PASS");$report.Add("Edge: PASS");$report.Add("VS Code: $codeStatus");$report.Add("Windows Terminal: $terminalStatus");$report.Add("WordPad: $wordPadStatus");$report.Add("Word Desktop: $wordStatus")
  $report.Add("Session-wide layout after one activation: $sessionStatus")
  if($terminalStatus -eq "PASS" -and $sessionStatus -eq "PASS"){
    $report.Add("Overall: PASS - Notepad, Chrome, Edge, VS Code and Windows Terminal; session-wide layout retention PASS; Word Desktop: $wordStatus")
    Write-Host "PASS: Notepad, Chrome, Edge, VS Code and Windows Terminal typed successfully."
  } else {
    $report.Add("Overall: FAIL - Windows Terminal or cross-app session retention did not pass.")
  }
  if($terminalStatus -ne "PASS" -or $sessionStatus -ne "PASS"){
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    throw "Windows Terminal typing or session-wide cross-app layout retention failed."
  }
  if($wordStatus -ne "PASS"){Write-Warning "BLOCKED: Microsoft Word Desktop is unavailable; a runner with Office is required for that test."}
  if($UseTopbar) {
    $report.Add("[PASS] Top Bar click-to-real-typing completed through Notepad, Chrome, Edge, VS Code and Windows Terminal.")
  }
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
} catch {
  Stop-ActivationHost
  Stop-SubornoTopbarHost
  $report.Add("[FAIL] $($_.Exception.Message)")
  if($UseTopbar){Write-TopbarProgress "FAIL: $($_.Exception.Message)"}
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
  if ($env:SUBORNO_TSF_DIAGNOSTICS -and (Test-Path -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS)) {
    Write-Host "[DIAG] Suborno TSF activation/input event trace:"
    Get-Content -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS
  } else {
    Write-Host "[DIAG] No Suborno TSF activation trace was created at '$env:SUBORNO_TSF_DIAGNOSTICS'."
  }
  Write-Error $_
  exit 1
}

Stop-ActivationHost
Stop-SubornoTopbarHost
)
    if (-not $guidMatch.Success) {
      throw "Read-only active-profile query returned no parseable GUID: $stdout $stderr"
    }
    return $guidMatch.Groups[1].Value.ToUpperInvariant()
  } finally {
    $queryProcess.Dispose()
  }
}

function Select-SubornoProfileThroughWindowsInputSwitcher(
  $p,
  [IntPtr]$TargetWindow,
  [string]$ApplicationName
) {
  if ($TargetWindow -eq [IntPtr]::Zero) {
    throw "$ApplicationName cannot select a Suborno profile for a null target HWND."
  }

  $expectedGuid = $p.Guid.ToUpperInvariant()
  $targetHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($TargetWindow)
  $targetLangId = [int]($targetHkl.ToInt64() -band 0xFFFF)
  if ($targetLangId -ne 0x0845) {
    throw "$ApplicationName target thread must be bn-BD (LANGID 0x0845) before profile selection; actual HKL=0x$($targetHkl.ToInt64().ToString('X'))."
  }

  $beforeGuid = Get-ActiveSubornoProfileGuid
  $leftExpectedProfile = ($beforeGuid -ne $expectedGuid)
  Write-Host "[DIAG] $ApplicationName Windows input-switcher initial Suborno GUID=$beforeGuid; expected=$expectedGuid; target HKL=0x$($targetHkl.ToInt64().ToString('X'))."

  # If this profile is already selected, force a real transition away first.
  # Returning to the exact GUID proves the Windows picker processed a new
  # selection while the target editor was foreground.
  $deadline = [DateTime]::UtcNow.AddSeconds(25)
  for ($attempt = 1; $attempt -le 32 -and [DateTime]::UtcNow -lt $deadline; $attempt++) {
    [SubornoPhysicalKeyboard]::PressWindowsSpace()
    Start-Sleep -Milliseconds 250
    $activeGuid = Get-ActiveSubornoProfileGuid
    $threadHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($TargetWindow)
    Write-Host "[DIAG] $ApplicationName input-switcher step=$attempt active Suborno GUID=$activeGuid; target HKL=0x$($threadHkl.ToInt64().ToString('X'))."

    if ($activeGuid -ne $expectedGuid) {
      $leftExpectedProfile = $true
      continue
    }
    if (-not $leftExpectedProfile) { continue }

    $stable = $true
    for ($sample = 0; $sample -lt 3; $sample++) {
      Start-Sleep -Milliseconds 120
      if ((Get-ActiveSubornoProfileGuid) -ne $expectedGuid) {
        $stable = $false
        break
      }
    }
    if (-not $stable) { continue }

    $substituteDeadline = [DateTime]::UtcNow.AddSeconds(5)
    $threadHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($TargetWindow)
    while ($threadHkl -ne $hkl -and [DateTime]::UtcNow -lt $substituteDeadline) {
      Start-Sleep -Milliseconds 100
      $threadHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($TargetWindow)
    }
    if ($threadHkl -ne $hkl) {
      throw "$ApplicationName Windows selected $expectedGuid, but target thread did not adopt the registered US substitute HKL; actual=0x$($threadHkl.ToInt64().ToString('X')), expected=0x$($hkl.ToInt64().ToString('X'))."
    }

    $script:ProfileActivationCount++
    $script:LastActivatedProfileGuid = $expectedGuid
    $script:SelectedSubornoProfileGuid = $expectedGuid
    Write-Host "[PASS] Windows input switcher selected $($p.Name) ($expectedGuid) while $ApplicationName was the foreground client; target HKL=0x$($threadHkl.ToInt64().ToString('X'))."
    return
  }

  $finalGuid = Get-ActiveSubornoProfileGuid
  throw "$ApplicationName could not select $($p.Name) through the Windows input switcher within 25 seconds (initial=$beforeGuid, final=$finalGuid, expected=$expectedGuid)."
}

function Ensure-SubornoProfileSelected($p, [IntPtr]$TargetWindow, [string]$ApplicationName) {
  if (-not $UseTopbar) {
    Select-SubornoProfileThroughWindowsInputSwitcher $p $TargetWindow $ApplicationName
    return
  }
  if (-not $script:SubornoProfileSelectedBySwitcher) {
    Select-SubornoProfileThroughWindowsInputSwitcher $p $TargetWindow $ApplicationName
    $script:SubornoProfileSelectedBySwitcher = $true
  }
}

function Activate-Profile($p) {
  if (-not $UseTopbar) {
    throw "Activate-Profile is reserved for Top Bar internal-layout selection. Use the Windows input switcher for registered TSF profile selection."
  }
  Select-Layout-From-Topbar $p
  $script:ProfileActivationCount++
  $script:LastActivatedProfileGuid = $p.Guid
}
function Type-Text($text) {
  [SubornoPhysicalKeyboard]::Chord(0x11,0x41)
  [SubornoPhysicalKeyboard]::Press(0x08)
  [SubornoPhysicalKeyboard]::Type($text,$hkl)
  Start-Sleep -Milliseconds 350
}

function Test-Notepad([object[]]$SelectedProfiles = $profiles, [switch]$KeepCurrentProfile) {
  $exe=Join-Path $env:WINDIR "System32\notepad.exe"
  if(!(Test-Path $exe)){throw "Notepad.exe is unavailable."}
  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Notepad: preparing profile $($p.Name) before launching the TSF client."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("suborno-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $null=Start-Process -FilePath $exe -ArgumentList ([char]34 + $file + [char]34)
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "Notepad window not found for $leaf."}
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if($UseTopbar -and -not $KeepCurrentProfile){Activate-Profile $p}
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "Notepad"
      } else {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "Notepad" $p.Guid
      }
      Write-TopbarProgress "Notepad: $($p.Name) profile selected before app startup; sending real keys."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 200
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual=[IO.File]::ReadAllText($file)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "Notepad $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
      $report.Add("[PASS] Notepad .txt - $($p.Name) - $actual")
      Write-TopbarProgress "Notepad: PASS for $($p.Name); verified '$actual'."
      Write-Host "[PASS] Notepad .txt - $($p.Name)"
    } finally {
      Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
}

function WD([string]$base,[string]$method,[string]$path,$body=$null) {
  $params=@{Uri="$base$path";Method=$method;TimeoutSec=20;UseBasicParsing=$true}
  if($null -ne $body){$params.ContentType="application/json";$params.Body=($body|ConvertTo-Json -Depth 10 -Compress)}
  Invoke-RestMethod @params
}
function Test-Browser(
  [string]$browser,
  [string]$processName,
  [string]$driverPath,
  [string]$optionName,
  [int]$port,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!(Test-Path $driverPath)){throw "$browser driver not found: $driverPath"}
  $profilePreactivatedBeforeBrowserLaunch = $false
  if (-not $KeepCurrentProfile -and -not $UseTopbar -and $SelectedProfiles.Count -gt 0) {
    Activate-Profile $SelectedProfiles[0]
    $profilePreactivatedBeforeBrowserLaunch = $true
  }
  Write-TopbarProgress "${browser}: starting WebDriver/browser session."
  $title="Suborno TSF Browser Typing Validation"
  $htmlPath=Join-Path $env:RUNNER_TEMP "suborno-browser-typing.html"
  $html=@"
<!doctype html><html><head><meta charset="utf-8"><title>$title</title></head><body>
<label for="tsf-input">Suborno TSF input</label><input id="tsf-input" aria-label="Suborno TSF input">
<label for="tsf-area">Suborno TSF textarea</label><textarea id="tsf-area" aria-label="Suborno TSF textarea"></textarea>
</body></html>
"@
  [IO.File]::WriteAllText($htmlPath,$html,[Text.UTF8Encoding]::new($false))
  $userData=Join-Path $env:RUNNER_TEMP ("suborno-"+$browser.ToLowerInvariant()+"-profile")
  New-Item -ItemType Directory -Path $userData -Force|Out-Null
  $driver=Start-Process -FilePath $driverPath -ArgumentList "--port=$port" -WindowStyle Hidden -PassThru
  $base="http://127.0.0.1:$port";$session=$null
  try {
    $until=[DateTime]::UtcNow.AddSeconds(25);$ready=$false
    do {try{$null=WD $base "GET" "/status";$ready=$true}catch{Start-Sleep -Milliseconds 250}}while(!$ready -and [DateTime]::UtcNow -lt $until)
    if(!$ready){throw "$browser WebDriver did not start."}
    $options=@{browserName=$browser}
    $options[$optionName]=@{args=@("--no-first-run","--no-default-browser-check","--disable-popup-blocking","--user-data-dir=$userData")}
    $created=WD $base "POST" "/session" @{capabilities=@{alwaysMatch=$options}}
    $session=$created.value.sessionId
    if(!$session){throw "$browser WebDriver did not create a session."}
    $null=WD $base "POST" "/session/$session/url" @{url=([Uri]::new($htmlPath)).AbsoluteUri}
    Start-Sleep -Seconds 2
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process -Name $processName -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$title*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "Visible $browser application window not found."}
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    Start-Sleep -Milliseconds 250

    foreach($p in $SelectedProfiles) {
      Write-TopbarProgress "${browser}: starting profile $($p.Name)."
      $isInitialProfileAlreadyActive = $profilePreactivatedBeforeBrowserLaunch -and
        $SelectedProfiles.Count -gt 0 -and $p.Guid -ceq $SelectedProfiles[0].Guid
      if (-not $KeepCurrentProfile -and -not $isInitialProfileAlreadyActive) { Activate-Profile $p }

      # TSF activation can move the foreground to the helper process. Restore
      # the real browser window before preparing its editor for physical input.
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 250

      foreach($field in @(@{Css="#tsf-input";Name="input";Id="tsf-input"},@{Css="#tsf-area";Name="textarea";Id="tsf-area"})) {
        Write-TopbarProgress "${browser}: preparing $($field.Name) for $($p.Name)."
        $found=WD $base "POST" "/session/$session/element" @{using="css selector";value=$field.Css}
        $element=$found.value.'element-6066-11e4-a52e-4f735466cecf'
        if(!$element){throw "$browser $($field.Name) element was not found."}
        $null=WD $base "POST" "/session/$session/element/$element/click" @{}

        # Ensure the intended editor has focus before physical keys are sent.
        # This avoids sending early English keys while Edge creates its TSF
        # edit context after an input/textarea focus transition.
        $focusDeadline=[DateTime]::UtcNow.AddSeconds(3)
        $activeElementId=""
        do {
          $focusResult=WD $base "POST" "/session/$session/execute/sync" @{
            script="return document.activeElement ? document.activeElement.id : '';"
            args=@()
          }
          $activeElementId=[string]$focusResult.value
          if($activeElementId -ne $field.Id){Start-Sleep -Milliseconds 50}
        } while($activeElementId -ne $field.Id -and [DateTime]::UtcNow -lt $focusDeadline)
        if($activeElementId -ne $field.Id) {
          throw "$browser $($field.Name) focus was not established; expected '$($field.Id)', got '$activeElementId'."
        }
        Start-Sleep -Milliseconds 400
        $focusResult=WD $base "POST" "/session/$session/execute/sync" @{
          script="return document.activeElement ? document.activeElement.id : '';"
          args=@()
        }
        $activeElementId=[string]$focusResult.value
        if($activeElementId -ne $field.Id) {
          throw "$browser $($field.Name) lost focus before physical typing; active element '$activeElementId'."
        }

        $browserPid = [SubornoPhysicalKeyboard]::GetWindowProcessId($window.MainWindowHandle)
        if ($UseTopbar) {
          Write-TsfActivationDiagnostics $browserPid $browser
        } else {
          Write-TsfActivationDiagnostics $browserPid $browser $p.Guid
        }

        Type-Text $p.Input
        $result=WD $base "GET" "/session/$session/element/$element/property/value"
        $actual=[string]$result.value
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "$browser $($field.Name) $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
        $report.Add("[PASS] $browser $($field.Name) - $($p.Name) - $actual")
        Write-TopbarProgress "$browser $($field.Name): PASS for $($p.Name)."
        Write-Host "[PASS] $browser $($field.Name) - $($p.Name)"
      }
    }
  } finally {
    if($session){try{$null=WD $base "DELETE" "/session/$session"}catch{}}
    if($driver -and !$driver.HasExited){Stop-Process -Id $driver.Id -Force -ErrorAction SilentlyContinue}
    Get-Process -Name $processName -ErrorAction SilentlyContinue |
      Where-Object {$_.StartTime -gt (Get-Date).AddMinutes(-10)} |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
}

function Find-WordPadExe {
  $pf86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Windows NT\Accessories\wordpad.exe"),
    (Join-Path $pf86 "Windows NT\Accessories\wordpad.exe"),
    (Join-Path $env:WINDIR "write.exe")
  )
  foreach($path in $paths){if($path -and (Test-Path $path)){return $path}}
  $command=Get-Command wordpad.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  return $null
}
function Read-WordPadDocumentText([string]$path) {
  $reader = New-Object -TypeName System.Windows.Forms.RichTextBox
  try {
    $reader.LoadFile($path, [System.Windows.Forms.RichTextBoxStreamType]::RichText)
    return [string]$reader.Text
  } finally {
    $reader.Dispose()
  }
}

function Test-WordPad([string]$wordPadExe) {
  if(!$wordPadExe){
    $report.Add("[BLOCKED] WordPad - wordpad.exe is not installed on this Windows runner.")
    Write-Warning "BLOCKED: WordPad is not installed on this Windows runner."
    return "BLOCKED"
  }
  foreach($p in $profiles) {
    # Start WordPad first so its real editor thread has a TSF text store and
    # can select the required Bengali input language. Activate the Suborno
    # profile only after that target-thread language identity is established.
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-WordPad-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".rtf")
    $rtf="{\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}\f0\fs22 }"
    [IO.File]::WriteAllText($file,$rtf,[Text.Encoding]::ASCII)
    $leaf=[IO.Path]::GetFileName($file)
    $startedAt=Get-Date
    $startedProcess=Start-Process -FilePath $wordPadExe -ArgumentList ([char]34+$file+[char]34) -PassThru
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Sort-Object StartTime -Descending |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){
      $processDiagnostics=Get-Process -Name wordpad -ErrorAction SilentlyContinue |
        Select-Object Id,StartTime,MainWindowHandle,MainWindowTitle |
        Format-Table -AutoSize | Out-String
      throw "WordPad main window was not found for $leaf. Processes: $processDiagnostics"
    }
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      $editorHandle=[SubornoPhysicalKeyboard]::FocusTextEditor($window.MainWindowHandle)
      [SubornoPhysicalKeyboard]::ClickTextEditor($editorHandle)
      $editorClass = [SubornoPhysicalKeyboard]::GetWindowClassName($editorHandle)
      if ($editorClass -match 'RICHEDIT') {
        $editorStyle = [SubornoPhysicalKeyboard]::GetRichEditEditStyle($editorHandle)
        $tsfStyleEnabled = (($editorStyle -band 0x00010000) -ne 0)
        Write-Host ("[DIAG] WordPad editor class={0}; EM_GETEDITSTYLE=0x{1:X8}; SES_USECTF={2}." -f $editorClass,$editorStyle,[int]$tsfStyleEnabled)
      } else {
        Write-Host "[DIAG] WordPad editor class=$editorClass; Rich Edit TSF style query is not applicable."
      }

      # Request the input-language change on the focused Rich Edit child,
      # not the top-level frame. The receiving window belongs to WordPad's
      # GUI thread and is the actual TSF text-store target for this test.
      $requestedHkl = [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage($editorHandle)
      Start-Sleep -Milliseconds 250
      $targetPid=[SubornoPhysicalKeyboard]::GetWindowProcessId($editorHandle)
      $inputLanguageHkl=[SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      Write-Host ("[DIAG] WordPad {0}: requested bn-BD HKL=0x{1:X}; target-thread HKL before selecting Suborno=0x{2:X}." -f $p.Name,$requestedHkl.ToInt64(),$inputLanguageHkl.ToInt64())
      if ($inputLanguageHkl -ne $requestedHkl) {
        throw ("WordPad {0}: target editor thread did not accept the requested bn-BD input language; actual HKL=0x{1:X}, requested HKL=0x{2:X}." -f $p.Name,$inputLanguageHkl.ToInt64(),$requestedHkl.ToInt64())
      }

      # Now that the focused editor thread has LANGID 0x0845, ask TSF to
      # activate the registered Suborno profile for the desktop session.
      # Windows should apply that profile's registered US substitute HKL
      # (00000409) to the target thread and load the TIP in WordPad itself.
      Activate-Profile $p
      Write-TsfActivationDiagnostics ([uint32]$targetPid) "WordPad" $p.Guid
      # The selector process has exited; restore focus to WordPad's actual
      # text-store window before checking the substitute HKL or sending keys.
      $editorHandle = [SubornoPhysicalKeyboard]::FocusTextEditor($window.MainWindowHandle)
      [SubornoPhysicalKeyboard]::ClickTextEditor($editorHandle)

      # The TSF activation callback and Windows' substitute-HKL notification
      # are asynchronous. Verify the target GUI thread after the callback,
      # with a bounded wait rather than sampling the old HKL immediately.
      $substituteDeadline = [DateTime]::UtcNow.AddSeconds(5)
      $activeHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      while ($activeHkl -ne $hkl -and [DateTime]::UtcNow -lt $substituteDeadline) {
        Start-Sleep -Milliseconds 100
        $activeHkl = [SubornoPhysicalKeyboard]::GetThreadKeyboardLayout($editorHandle)
      }

      Write-Host "[DIAG] WordPad target editor PID=$targetPid; focused Rich Edit HWND=0x$($editorHandle.ToInt64().ToString('X'))."
      Write-Host ("[DIAG] WordPad {0}: target-thread HKL after Suborno profile activation=0x{1:X}; expected US substitute HKL=0x{2:X}" -f $p.Name,$activeHkl.ToInt64(),$hkl.ToInt64())
      if($activeHkl -ne $hkl) {
        throw ("WordPad {0}: target thread did not adopt the registered US substitute after TSF activation; actual HKL=0x{1:X}, expected HKL=0x{2:X}." -f $p.Name,$activeHkl.ToInt64(),$hkl.ToInt64())
      }
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual = Read-WordPadDocumentText $file
      $actualText = $actual.TrimEnd([char]13,[char]10,[char]7)
      if($actualText.TrimEnd() -cne $p.Expected.TrimEnd()){
        throw "WordPad $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actualText.TrimEnd())'."
      }
      $report.Add("[PASS] WordPad - $($p.Name) - $($actualText.TrimEnd())")
      Write-Host "[PASS] WordPad - $($p.Name)"

      if ($VerifyProfileRestoreAndFailureRecovery -and
          -not $script:ProfileRecoveryChecksCompleted -and
          $p.Name -eq $profiles[-1].Name) {
        # Run profile capture/restore and injected-failure recovery only after
        # all five real typing checks have completed. Those helper processes
        # initialize their own TSF language context, which can alter the
        # session-wide input language when they exit. Keep WordPad focused for
        # the recovery probes, but never let them contaminate typing assertions.
        Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-restore-active' -TimeoutSeconds 20 -Purpose "exact active Windows input profile capture/restore" | Out-Null
        $report.Add("[PASS] Exact active Windows input profile capture/restore with focused WordPad editor.")
        Write-Host "[PASS] Exact active Windows input profile capture/restore with focused WordPad editor."
        Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-failed-activation-recovery' -TimeoutSeconds 30 -Purpose "injected TSF activation-failure recovery" | Out-Null
        $report.Add("[PASS] Injected TSF activation-failure recovery with focused WordPad editor.")
        Write-Host "[PASS] Injected TSF activation-failure recovery with focused WordPad editor."
        $script:ProfileRecoveryChecksCompleted = $true
      }
    } finally {
      Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
  if($VerifyProfileRestoreAndFailureRecovery) {
    # This contract probe intentionally runs against a non-Bengali language.
    # Keep it after every real WordPad typing assertion so it cannot poison
    # the 0x0845 context required by the actual text-service E2E.
    Invoke-TopbarProcessBounded -FilePath $activator -Arguments '--verify-current-language-activation' -TimeoutSeconds 30 -Purpose "Borno Bengali profile activation with unchanged Windows input language" | Out-Null
    $report.Add("[PASS] Borno Bengali profile activation under the current Windows input language and exact rollback passed after WordPad typing.")
    Write-Host "[PASS] Borno mismatch-language contract and exact rollback verified after WordPad typing."
  }
  return "PASS"
}


function Find-VSCodeExe {
  $programFilesX86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Microsoft VS Code\Code.exe"),
    (Join-Path $programFilesX86 "Microsoft VS Code\Code.exe"),
    (Join-Path $env:LOCALAPPDATA "Programs\Microsoft VS Code\Code.exe")
  )
  foreach($path in $paths){if($path -and (Test-Path $path)){return $path}}
  $command=Get-Command code.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  return $null
}

function Read-TextFileWithTransientLockRetry(
  [string]$Path,
  [int]$TimeoutMilliseconds = 1000
) {
  $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMilliseconds)
  $lastIOException = $null
  while ([DateTime]::UtcNow -lt $deadline) {
    $stream = $null
    $reader = $null
    try {
      $stream = [IO.File]::Open(
        $Path,
        [IO.FileMode]::Open,
        [IO.FileAccess]::Read,
        ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
      )
      $reader = [IO.StreamReader]::new($stream, [Text.Encoding]::UTF8, $true)
      return $reader.ReadToEnd()
    } catch [System.IO.IOException] {
      # VS Code can briefly hold the document while its save/replace completes.
      # Retry the read; do not treat a sharing violation as a typing success.
      $lastIOException = $_.Exception.Message
    } finally {
      if ($null -ne $reader) {
        $reader.Dispose()
      } elseif ($null -ne $stream) {
        $stream.Dispose()
      }
    }
    Start-Sleep -Milliseconds 100
  }
  if ($lastIOException) {
    throw "Could not read '$Path' after ${TimeoutMilliseconds}ms because another process kept it locked: $lastIOException"
  }
  throw "Could not read '$Path' within ${TimeoutMilliseconds}ms."
}

function Test-VSCode(
  [string]$CodeExe,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!$CodeExe){
    $report.Add("[BLOCKED] VS Code - Code.exe is not installed on this runner.")
    Write-Warning "BLOCKED: Visual Studio Code is not installed."
    return "BLOCKED"
  }

  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "VS Code: preparing profile $($p.Name) before launching Code.exe."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-VSCode-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $userData=Join-Path $env:RUNNER_TEMP ("suborno-vscode-"+[guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $userData -Force|Out-Null
    $startedAt=Get-Date
    $arguments='--disable-extensions --disable-updates --skip-welcome --user-data-dir="'+$userData+'" --new-window "'+$file+'"'
    $null=Start-Process -FilePath $CodeExe -ArgumentList $arguments
    $until=[DateTime]::UtcNow.AddSeconds(30);$window=$null
    do {
      $window=Get-Process -Name Code -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2) -and $_.MainWindowTitle -like "*$leaf*"} |
        Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 300}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "VS Code editor window was not found for $leaf."}

    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if ($UseTopbar -and -not $KeepCurrentProfile) { Activate-Profile $p }
      Write-TopbarProgress "VS Code: $($p.Name) profile selected before editor input; sending real keys."
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle,$false)
      Start-Sleep -Milliseconds 250
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "VS Code"
      } else {
        Write-TsfActivationDiagnostics ([uint32]$window.Id) "VS Code" $p.Guid
      }
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      $until=[DateTime]::UtcNow.AddSeconds(10);$actual=""
      $lastVscodeReadError = $null
      do {
        if(Test-Path -LiteralPath $file){
          try {
            $actual = Read-TextFileWithTransientLockRetry -Path $file -TimeoutMilliseconds 1000
            $lastVscodeReadError = $null
          } catch [System.IO.IOException] {
            # The outer bounded loop continues; persistent locking will produce
            # a clear diagnostic at the end of the existing 10-second deadline.
            $lastVscodeReadError = $_.Exception.Message
          }
        }
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while($actual.TrimEnd() -cne $p.Expected.TrimEnd() -and [DateTime]::UtcNow -lt $until)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){
        $readDiagnostic = if ($lastVscodeReadError) { " Last file-read error: $lastVscodeReadError" } else { "" }
        throw "VS Code $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'.$readDiagnostic"
      }
      $report.Add("[PASS] VS Code .txt - $($p.Name) - $actual")
      Write-TopbarProgress "VS Code: PASS for $($p.Name)."
      Write-Host "[PASS] VS Code .txt - $($p.Name)"
    } finally {
      Get-Process -Name Code -ErrorAction SilentlyContinue |
        Where-Object {$_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  }
  return "PASS"
}

function Find-WindowsTerminalExe {
  $command=Get-Command wt.exe -ErrorAction SilentlyContinue
  if($command){return $command.Source}
  $alias=Join-Path $env:LOCALAPPDATA "Microsoft\WindowsApps\wt.exe"
  if(Test-Path $alias){return $alias}
  $package=Get-AppxPackage -Name Microsoft.WindowsTerminal -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if($package -and $package.InstallLocation){
    $exe=Join-Path $package.InstallLocation "WindowsTerminal.exe"
    if(Test-Path $exe){return $exe}
  }
  return $null
}

function Format-TerminalUnicodeUnits([string]$value) {
  if($null -eq $value){return "<null>"}
  return (($value.ToCharArray() | ForEach-Object { "U+{0:X4}" -f [int]$_ }) -join " ")
}

function Test-WindowsTerminal(
  [string]$TerminalExe,
  [object[]]$SelectedProfiles = $profiles,
  [switch]$KeepCurrentProfile
) {
  if(!$TerminalExe){
    $report.Add("[BLOCKED] Windows Terminal - wt.exe is not installed or registered for this user.")
    Write-Warning "BLOCKED: Windows Terminal is not installed for this user."
    return "BLOCKED"
  }

  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Windows Terminal: preparing profile $($p.Name) before launching a terminal window."
    if (-not $KeepCurrentProfile -and -not $UseTopbar) { Activate-Profile $p }
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    if(Test-Path $file){Remove-Item -LiteralPath $file -Force}
    $consoleScript=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+[guid]::NewGuid().ToString("N")+".ps1")
    $scriptContent=@'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;

public static class SubornoTerminalUnicodeInput
{
    private const int StandardInputHandle = -10;

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr GetStdHandle(int standardHandle);

    [DllImport("kernel32.dll", EntryPoint = "ReadConsoleW", CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    private static extern bool ReadConsole(
        IntPtr consoleInput,
        StringBuilder buffer,
        uint charactersToRead,
        out uint charactersRead,
        IntPtr control);

    public static string ReadLine()
    {
        IntPtr input = GetStdHandle(StandardInputHandle);
        if (input == IntPtr.Zero || input == new IntPtr(-1))
            throw new InvalidOperationException("The Windows Terminal standard-input handle is invalid.");

        StringBuilder buffer = new StringBuilder(4096);
        uint charactersRead;
        if (!ReadConsole(input, buffer, (uint)buffer.Capacity, out charactersRead, IntPtr.Zero))
        {
            int error = Marshal.GetLastWin32Error();
            throw new InvalidOperationException("ReadConsoleW failed with Win32 error " + error + ".");
        }

        return buffer.ToString(0, (int)charactersRead).TrimEnd('\r', '\n');
    }
}
"@
$typedLine = [SubornoTerminalUnicodeInput]::ReadLine()
[IO.File]::WriteAllText($args[0], $typedLine, [Text.UTF8Encoding]::new($false))
'@
    [IO.File]::WriteAllText($consoleScript,$scriptContent,[Text.UTF8Encoding]::new($true))

    # Windows Terminal is single-instance: wt.exe commonly forwards a request
    # to an older WindowsTerminal.exe process. Snapshot existing HWNDs instead
    # of relying on process StartTime or a tab title being exposed in the titlebar.
    $existingWindowHandles=@{}
    foreach($existingHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
      $existingWindowHandles[[string]$existingHandle.ToInt64()]=$true
    }

    $arguments='-w new powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "'+$consoleScript+'" "'+$file+'"'
    $windowHandle=[IntPtr]::Zero
    $null=Start-Process -FilePath $TerminalExe -ArgumentList $arguments
    $until=[DateTime]::UtcNow.AddSeconds(30)
    do {
      foreach($candidateHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
        if(-not $existingWindowHandles.ContainsKey([string]$candidateHandle.ToInt64())){
          $windowHandle=$candidateHandle
          break
        }
      }
      if($windowHandle -eq [IntPtr]::Zero){Start-Sleep -Milliseconds 300}
    } while($windowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
    if($windowHandle -eq [IntPtr]::Zero){
      $visibleCount=([SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")).Count
      throw "Windows Terminal did not create a new top-level window for $($p.Name) within 30 seconds (visible Terminal windows: $visibleCount)."
    }

    try {
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage($windowHandle) | Out-Null
      if ($UseTopbar -and -not $KeepCurrentProfile) { Activate-Profile $p }
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      $terminalPid = [SubornoPhysicalKeyboard]::GetWindowProcessId($windowHandle)
      if ($UseTopbar) {
        Write-TsfActivationDiagnostics $terminalPid "Windows Terminal"
      } else {
        Write-TsfActivationDiagnostics $terminalPid "Windows Terminal" $p.Guid
      }
      Write-TopbarProgress "Windows Terminal: $($p.Name) profile active with the registered US substitute; sending real keys."
      Start-Sleep -Seconds 3
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Press(0x0D)
      $until=[DateTime]::UtcNow.AddSeconds(15);$actual=$null
      do {
        if(Test-Path $file){$actual=[IO.File]::ReadAllText($file)}
        if($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while(($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()) -and [DateTime]::UtcNow -lt $until)
      if($null -eq $actual -or $actual.TrimEnd() -cne $p.Expected.TrimEnd()){
        $actualText = if($null -eq $actual){"<null>"}else{$actual.TrimEnd()}
        $actualUnits = Format-TerminalUnicodeUnits $actualText
        $expectedUnits = Format-TerminalUnicodeUnits $p.Expected.TrimEnd()
        throw "Windows Terminal $($p.Name): expected '$($p.Expected.TrimEnd())' [$expectedUnits], got '$actualText' [$actualUnits]."
      }
      $report.Add("[PASS] Windows Terminal PowerShell input - $($p.Name) - $actual")
      Write-TopbarProgress "Windows Terminal: PASS for $($p.Name)."
      Write-Host "[PASS] Windows Terminal - $($p.Name)"
    } finally {
      [SubornoPhysicalKeyboard]::CloseWindow($windowHandle)
    }
  }
  return "PASS"
}

function Find-WordExe {
  $pf86=[Environment]::GetFolderPath("ProgramFilesX86")
  $paths=@(
    (Join-Path $env:ProgramFiles "Microsoft Office\root\Office16\WINWORD.EXE"),
    (Join-Path $pf86 "Microsoft Office\root\Office16\WINWORD.EXE"),
    (Join-Path $env:ProgramFiles "Microsoft Office\Office16\WINWORD.EXE"),
    (Join-Path $pf86 "Microsoft Office\Office16\WINWORD.EXE")
  )
  foreach($p in $paths){if($p -and (Test-Path $p)){return $p}}
  $cmd=Get-Command winword.exe -ErrorAction SilentlyContinue
  if($cmd){return $cmd.Source}
  return $null
}
function Test-Word([string]$wordExe) {
  if(!$wordExe){
    $report.Add("[BLOCKED] Microsoft Word Desktop - WINWORD.EXE not installed on GitHub-hosted runner.")
    Write-Warning "BLOCKED: Microsoft Word Desktop is not installed on this runner."
    return "BLOCKED"
  }
  $word=$null
  try {
    $word=New-Object -ComObject Word.Application
    $word.Visible=$true;$word.DisplayAlerts=0
    foreach($p in $profiles) {
      $doc=$word.Documents.Add()
      $selection=$word.Selection
      $selection.SetRange(0,0)
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      [SubornoPhysicalKeyboard]::RequestBengaliInputLanguage([IntPtr]$word.ActiveWindow.Hwnd) | Out-Null
      Activate-Profile $p
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      $selection=$word.Selection
      $selection.SetRange(0,0)
      Start-Sleep -Milliseconds 200
      [SubornoPhysicalKeyboard]::Type($p.Input,$hkl)
      Start-Sleep -Milliseconds 400
      $actual=([string]$doc.Content.Text).TrimEnd([char]13,[char]7)
      if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){throw "Word $($p.Name): expected '$($p.Expected.TrimEnd())', got '$($actual.TrimEnd())'."}
      $docx=Join-Path $env:RUNNER_TEMP ("Suborno-Word-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".docx")
      $doc.SaveAs2($docx,16)
      if(!(Test-Path $docx)){throw "Word failed to save $docx"}
      $report.Add("[PASS] Microsoft Word Desktop - $($p.Name) - saved .docx")
      Write-Host "[PASS] Microsoft Word Desktop - $($p.Name)"
      $doc.Close($false)
      [void][Runtime.InteropServices.Marshal]::ReleaseComObject($doc)
    }
    return "PASS"
  } finally {
    if($word){try{$word.Quit($false)}catch{};[void][Runtime.InteropServices.Marshal]::ReleaseComObject($word)}
    [GC]::Collect();[GC]::WaitForPendingFinalizers()
  }
}

try {
  Ensure-TsfSessionRuntime
  if($UseTopbar) {
    Write-TopbarProgress "Starting the fresh installed Top Bar application host."
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Write-TopbarProgress "Top Bar host is alive; beginning five-app physical click sequence."
  }
  if($UseTopbar) {
    # Avro must be first: this proves English/IME-disabled -> Top Bar Avro
    # activation works without a preceding Borno selection turning the IME on.
    $topbarProfiles = @(
      $profiles | Where-Object { $_.Name -eq "Avro Phonetic" }
    ) + @(
      $profiles | Where-Object { $_.Name -eq "Borno Phonetic" }
    )
    if($topbarProfiles.Count -ne 2 -or @($topbarProfiles | Where-Object { $_.Guid }).Count -ne 2) {
      throw "Top Bar E2E requires exactly the Borno Phonetic and Avro Phonetic profiles."
    }

    Write-TopbarProgress "App sequence 1/5: Notepad."
    Write-Host "[TOPBAR E2E] 1/5: real Top Bar click -> Notepad typing."
    Test-Notepad -SelectedProfiles $topbarProfiles
    $report.Add("[PASS] Top Bar Avro phrase regression: physical typing 'amar sonar bangla' produced the verified Bengali phrase in Notepad.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 2/5: Chrome."
    Write-Host "[TOPBAR E2E] 2/5: real Top Bar click -> Chrome input/textarea typing."
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9525 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 3/5: Edge."
    Write-Host "[TOPBAR E2E] 3/5: real Top Bar click -> Edge input/textarea typing."
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9526 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 4/5: VS Code."
    Write-Host "[TOPBAR E2E] 4/5: real Top Bar click -> VS Code TXT typing."
    $codeExe = Find-VSCodeExe
    if(-not $codeExe) { throw "VS Code Code.exe is unavailable for Top Bar E2E." }
    Test-VSCode -CodeExe $codeExe -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 5/5: Windows Terminal."
    Write-Host "[TOPBAR E2E] 5/5: real Top Bar click -> Windows Terminal PowerShell input."
    $terminalExe = Find-WindowsTerminalExe
    if(-not $terminalExe) { throw "Windows Terminal wt.exe is unavailable for Top Bar E2E." }
    $terminalStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles $topbarProfiles
    if($terminalStatus -ne "PASS") { throw "Windows Terminal Top Bar typing returned $terminalStatus." }
    $report.Add("[PASS] Top Bar click-to-real-typing completed through Notepad, Chrome, Edge, VS Code and Windows Terminal.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "All five applications and both layouts passed. Stopping Top Bar host."
    Stop-SubornoTopbarHost
    Write-TopbarProgress "Top Bar host cleanup completed."
    Write-Host "PASS: physical Top Bar click -> Borno/Avro -> verified Bengali Unicode typing in all five desktop applications."
    exit 0
  }

  if($OnlyWordPad) {
    $wordPadStatus=Test-WordPad (Find-WordPadExe)
    if($wordPadStatus -ne "PASS"){throw "WordPad is not available or its real-keyboard typing test did not pass."}
    $report.Add("WordPad: PASS")
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Stop-ActivationHost
    Stop-SubornoTopbarHost
    Write-Host "PASS: WordPad accepted real keyboard input for all selected Suborno layouts."
    exit 0
  }
  Test-Notepad
  Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9515
  Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9516

  $codeExe=Find-VSCodeExe
  $terminalExe=Find-WindowsTerminalExe
  $codeStatus=Test-VSCode -CodeExe $codeExe

  # Prove session-wide behavior with one Avro activation. The browser helpers
  # deliberately skip Activate-Profile in this sequence, just like Notepad/Code.
  $sessionStatus="FAIL"
  $sessionProfile=$profiles | Where-Object {$_.Name -eq "Avro Phonetic"} | Select-Object -First 1
  if(!$sessionProfile){throw "Avro profile is missing from the E2E profile table."}
  try {
    Activate-Profile $sessionProfile
    $sessionActivationCount = $script:ProfileActivationCount
    $sessionProfileGuid = $script:LastActivatedProfileGuid
    Test-Notepad -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-VSCode -CodeExe $codeExe -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9517 -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9518 -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    $terminalSessionStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles @($sessionProfile) -KeepCurrentProfile
    Assert-ActivationHostAlive
    if($terminalSessionStatus -ne "PASS"){throw "Windows Terminal session-wide typing returned $terminalSessionStatus."}
    if($script:ProfileActivationCount -ne $sessionActivationCount){
      throw "The session test re-activated a TSF profile while switching applications (activation count changed from $sessionActivationCount to $script:ProfileActivationCount)."
    }
    if($script:LastActivatedProfileGuid -cne $sessionProfileGuid){
      throw "The session test changed the selected TSF profile GUID during application switching."
    }
    $sessionStatus="PASS"
    $report.Add("[PASS] One Avro activation retained across Notepad -> VS Code -> Chrome -> Edge -> Windows Terminal; profile activation count stayed $sessionActivationCount.")
  } catch {
    $report.Add("[FAIL] Session-wide cross-app layout retention: $($_.Exception.Message)")
    Write-Warning "Session-wide cross-app layout retention failed: $($_.Exception.Message)"
  }

  $terminalStatus="FAIL"
  try {
    $terminalStatus=Test-WindowsTerminal -TerminalExe $terminalExe
  } catch {
    $terminalStatus="FAIL"
    $report.Add("[FAIL] Windows Terminal five-layout typing: $($_.Exception.Message)")
    Write-Warning "Windows Terminal five-layout typing failed: $($_.Exception.Message)"
  }

  $wordPadStatus=Test-WordPad (Find-WordPadExe)
  $wordStatus=Test-Word (Find-WordExe)
  $report.Add("Notepad: PASS");$report.Add("Chrome: PASS");$report.Add("Edge: PASS");$report.Add("VS Code: $codeStatus");$report.Add("Windows Terminal: $terminalStatus");$report.Add("WordPad: $wordPadStatus");$report.Add("Word Desktop: $wordStatus")
  $report.Add("Session-wide layout after one activation: $sessionStatus")
  if($terminalStatus -eq "PASS" -and $sessionStatus -eq "PASS"){
    $report.Add("Overall: PASS - Notepad, Chrome, Edge, VS Code and Windows Terminal; session-wide layout retention PASS; Word Desktop: $wordStatus")
    Write-Host "PASS: Notepad, Chrome, Edge, VS Code and Windows Terminal typed successfully."
  } else {
    $report.Add("Overall: FAIL - Windows Terminal or cross-app session retention did not pass.")
  }
  if($terminalStatus -ne "PASS" -or $sessionStatus -ne "PASS"){
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    throw "Windows Terminal typing or session-wide cross-app layout retention failed."
  }
  if($wordStatus -ne "PASS"){Write-Warning "BLOCKED: Microsoft Word Desktop is unavailable; a runner with Office is required for that test."}
  if($UseTopbar) {
    $report.Add("[PASS] Top Bar click-to-real-typing completed through Notepad, Chrome, Edge, VS Code and Windows Terminal.")
  }
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
} catch {
  Stop-ActivationHost
  Stop-SubornoTopbarHost
  $report.Add("[FAIL] $($_.Exception.Message)")
  if($UseTopbar){Write-TopbarProgress "FAIL: $($_.Exception.Message)"}
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
  if ($env:SUBORNO_TSF_DIAGNOSTICS -and (Test-Path -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS)) {
    Write-Host "[DIAG] Suborno TSF activation/input event trace:"
    Get-Content -LiteralPath $env:SUBORNO_TSF_DIAGNOSTICS
  } else {
    Write-Host "[DIAG] No Suborno TSF activation trace was created at '$env:SUBORNO_TSF_DIAGNOSTICS'."
  }
  Write-Error $_
  exit 1
}

Stop-ActivationHost
Stop-SubornoTopbarHost
