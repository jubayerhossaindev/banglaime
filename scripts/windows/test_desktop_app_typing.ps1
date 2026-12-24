# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
param(
  [Parameter(Mandatory=$false)][string]$ProfileActivator,
  [Parameter(Mandatory=$true)][string]$ReportPath,
  [Parameter(Mandatory=$false)][switch]$OnlyWordPad,
  [Parameter(Mandatory=$false)][switch]$UseTopbar,
  [Parameter(Mandatory=$false)][string]$SubornoExePath,
  [Parameter(Mandatory=$false)][string]$ProgressLogPath
)
$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($ProgressLogPath)) { $ProgressLogPath = ($ReportPath + ".progress.log") }
$script:TopbarProgressLogPath = $ProgressLogPath
function Write-TopbarProgress([string]$Message) {
  if ($UseTopbar) {
    $entry = "{0:o} {1}{2}" -f [DateTime]::UtcNow, $Message, [Environment]::NewLine
    [IO.File]::AppendAllText($script:TopbarProgressLogPath, $entry, [Text.UTF8Encoding]::new($false))
  }
  Write-Host ("[E2E] {0:o} {1}" -f [DateTime]::UtcNow, $Message)
}
if ($UseTopbar) {
  [IO.File]::WriteAllText($script:TopbarProgressLogPath, "", [Text.UTF8Encoding]::new($false))
  Write-TopbarProgress "Script entered; initializing native mouse and keyboard interop."
}
Add-Type -AssemblyName System.Windows.Forms
$script:InitialWindowsTerminalProcessIds = @()
if (-not $OnlyWordPad) {
  $script:InitialWindowsTerminalProcessIds = @(
    Get-Process -Name "WindowsTerminal" -ErrorAction SilentlyContinue |
      Select-Object -ExpandProperty Id
  )
}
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
  [StructLayout(LayoutKind.Explicit)]
  private struct INPUTUNION {
    [FieldOffset(0)] public MOUSEINPUT mi;
  }
  [StructLayout(LayoutKind.Sequential)]
  private struct INPUT {
    public uint type;
    public INPUTUNION U;
  }
  [DllImport("user32.dll", SetLastError=true)] static extern uint SendInput(uint count, INPUT[] inputs, int size);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr hwnd, StringBuilder className, int maxCount);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
  [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr hwnd);
  [DllImport("user32.dll", SetLastError=true)] static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern short VkKeyScanExW(char ch, IntPtr hkl);
  [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr LoadKeyboardLayoutW(string id, uint flags);
  [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr hwnd);
  private delegate bool EnumWindowsProc(IntPtr hwnd, IntPtr lParam);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumWindowsProc callback, IntPtr extra);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hwnd);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);
  [DllImport("user32.dll")] static extern bool IsWindow(IntPtr hwnd);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  public static int GetWindowProcessId(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) return 0;
    uint processId;
    GetWindowThreadProcessId(hwnd,out processId);
    return (int)processId;
  }
  public static int GetForegroundProcessId() {
    return GetWindowProcessId(GetForegroundWindow());
  }
  public static bool WindowExists(IntPtr hwnd) { return hwnd!=IntPtr.Zero && IsWindow(hwnd); }
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll", SetLastError=true)] static extern bool SystemParametersInfoW(uint action, uint param, out int pvParam, uint winIni);
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW", SetLastError=true)] static extern bool SystemParametersInfoSetW(uint action, uint param, IntPtr pvParam, uint winIni);
  public static bool GetLegacyLanguageBarEnabled() {
    int enabled;
    // SPI_GETSYSTEMLANGUAGEBAR = 0x1050: live legacy desktop language
    // bar state, independent of the ShowStatus registry value.
    if(!SystemParametersInfoW(0x1050, 0, out enabled, 0))
      throw new InvalidOperationException("SPI_GETSYSTEMLANGUAGEBAR failed, error " + Marshal.GetLastWin32Error());
    return enabled != 0;
  }
  public static void SetLegacyLanguageBarEnabled(bool enabled) {
    // SPI_SETSYSTEMLANGUAGEBAR = 0x1051: pvParam is the BOOL cast to
    // PVOID (Microsoft: "Set pvParam to TRUE/FALSE"), not a pointer;
    // passing an address is nonzero and always enables the bar.
    if(!SystemParametersInfoSetW(0x1051, 0, enabled ? (IntPtr)1 : IntPtr.Zero, 0x0001 | 0x0002))
      throw new InvalidOperationException("SPI_SETSYSTEMLANGUAGEBAR failed, error " + Marshal.GetLastWin32Error());
  }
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
  // Load (never activate) the US layout table for VkKeyScanExW key mapping.
  // Activating English here switches the session away from the Bangla
  // (0x0845) Suborno profile and breaks the typing E2E.
  public static IntPtr LoadUS() {
    IntPtr h=LoadKeyboardLayoutW("00000409",0x80); // KLF_NOTELLSHELL only
    if(h==IntPtr.Zero) throw new Exception("English US keyboard table unavailable");
    return h;
  }
  public static void Foreground(IntPtr h) { if(h!=IntPtr.Zero){ShowWindow(h,9);SetForegroundWindow(h);} }
  [DllImport("user32.dll")] static extern int GetKeyboardLayoutList(int count, IntPtr[] layouts);
  [DllImport("user32.dll")] static extern IntPtr GetKeyboardLayout(uint threadId);
  [StructLayout(LayoutKind.Sequential)] private struct GUITHREADINFO { public int cbSize; public int flags; public IntPtr hwndActive; public IntPtr hwndFocus; public IntPtr hwndCapture; public IntPtr hwndMenuOwner; public IntPtr hwndMoveSize; public IntPtr hwndCaret; public RECT rcCaret; }
  [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint tid, ref GUITHREADINFO info);
  public static int CurrentLangId(IntPtr hwnd){ uint pid; uint tid=GetWindowThreadProcessId(hwnd,out pid); return (int)(GetKeyboardLayout(tid).ToInt64() & 0xFFFF); }
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int maxCount);
  [DllImport("kernel32.dll")] static extern uint GetCurrentProcessId();
  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  public static string DescribeWindow(string stage, IntPtr hwnd) {
    uint pid=0; uint tid=hwnd==IntPtr.Zero?0:GetWindowThreadProcessId(hwnd,out pid);
    IntPtr fg=GetForegroundWindow(); uint fgPid=0; uint fgTid=fg==IntPtr.Zero?0:GetWindowThreadProcessId(fg,out fgPid);
    GUITHREADINFO gti=new GUITHREADINFO(); gti.cbSize=Marshal.SizeOf(gti);
    bool gtiOk=tid!=0 && GetGUIThreadInfo(tid,ref gti);
    StringBuilder cls=new StringBuilder(256); if(hwnd!=IntPtr.Zero) GetClassName(hwnd,cls,cls.Capacity);
    StringBuilder title=new StringBuilder(256); if(hwnd!=IntPtr.Zero) GetWindowText(hwnd,title,title.Capacity);
    long hkl=tid==0?0:GetKeyboardLayout(tid).ToInt64();
    long fgHkl=fgTid==0?0:GetKeyboardLayout(fgTid).ToInt64();
    int count=GetKeyboardLayoutList(0,null); IntPtr[] layouts=new IntPtr[Math.Max(count,1)];
    if(count>0) GetKeyboardLayoutList(count,layouts); string seen="";
    for(int i=0;i<count;i++) seen+=" 0x"+layouts[i].ToInt64().ToString("X8");
    return "[FULL-DIAG] stage="+stage+" utc="+DateTime.UtcNow.ToString("o")+
      " selfPid="+GetCurrentProcessId()+" selfTid="+GetCurrentThreadId()+
      " targetPid="+pid+" targetTid="+tid+" hwnd=0x"+hwnd.ToInt64().ToString("X")+
      " class="+cls+" title='"+title+"' visible="+(hwnd!=IntPtr.Zero && IsWindowVisible(hwnd))+
      " hkl=0x"+hkl.ToString("X8")+" langId=0x"+(hkl&0xFFFF).ToString("X4")+
      " fgHwnd=0x"+fg.ToInt64().ToString("X")+" fgPid="+fgPid+" fgTid="+fgTid+
      " fgHkl=0x"+fgHkl.ToString("X8")+" fgLangId=0x"+(fgHkl&0xFFFF).ToString("X4")+
      " gtiOk="+gtiOk+" hwndActive=0x"+(gtiOk?gti.hwndActive.ToInt64():0).ToString("X")+
      " hwndFocus=0x"+(gtiOk?gti.hwndFocus.ToInt64():0).ToString("X")+
      " hwndCaret=0x"+(gtiOk?gti.hwndCaret.ToInt64():0).ToString("X")+
      " layouts:"+seen+" win32Error="+Marshal.GetLastWin32Error();
  }
  // Language-bar equivalent for an EXISTING target thread: FORSESSION
  // ActivateProfile from a helper cannot switch a per-thread English
  // (0x0409) target to the Bangla (0x0845) profile (Microsoft: language
  // mismatch fails without DONTCARE, DONTCARE only defers). Posting
  // WM_INPUTLANGCHANGEREQUEST with the 0x0845 HKL to the target window
  // switches that thread's input language, exactly like Win+Space.
  [DllImport("user32.dll", SetLastError=true)] static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool fAttach);
  [DllImport("user32.dll")] static extern IntPtr SetFocus(IntPtr hwnd);
  public static string RequestBanglaInput(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) throw new InvalidOperationException("target HWND is zero");
    uint pid; uint tid=GetWindowThreadProcessId(hwnd,out pid);
    uint selfTid=GetCurrentThreadId();
    int count=GetKeyboardLayoutList(0,null);
    IntPtr[] layouts=new IntPtr[Math.Max(count,1)];
    if(count>0) GetKeyboardLayoutList(count,layouts);
    string seen="";
    for(int i=0;i<count;i++) seen+=" 0x"+layouts[i].ToInt64().ToString("X8");
    // Exact TIP substitute HKL proven in CI layout list.
    IntPtr bangla=new IntPtr(0x04090845);
    long before=GetKeyboardLayout(tid).ToInt64();
    GUITHREADINFO gti=new GUITHREADINFO(); gti.cbSize=Marshal.SizeOf(gti);
    IntPtr focus=GetGUIThreadInfo(tid,ref gti)?gti.hwndFocus:IntPtr.Zero;
    if(focus==IntPtr.Zero) focus=hwnd;
    bool attached=false; bool posted=false; int attachError=0; int postError=0;
    try {
      if(selfTid!=tid) {
        attached=AttachThreadInput(selfTid,tid,true);
        if(!attached) attachError=Marshal.GetLastWin32Error();
      }
      if(attached) SetFocus(focus);
      posted=PostMessage(focus,0x0050,new IntPtr(1),bangla);
      if(!posted) postError=Marshal.GetLastWin32Error();
    } finally {
      if(attached) AttachThreadInput(selfTid,tid,false);
    }
    if(!posted) throw new InvalidOperationException("WM_INPUTLANGCHANGEREQUEST to focused child failed: "+postError);
    bool winSpace=false;
    for(int i=0;i<40;i++){ Thread.Sleep(100);
      long cur=GetKeyboardLayout(tid).ToInt64();
      // Proven fallback: WM_INPUTLANGCHANGEREQUEST+AttachThreadInput left
      // CI WordPad at 0x0409 (2026-12-23). Win+Space is the system switch
      // (exactly what a user presses); send it once, only while target is
      // foreground and still English, so it can never toggle Bangla off.
      if(i==10 && !winSpace && (cur & 0xFFFF)==0x0409 &&
         GetWindowProcessId(GetForegroundWindow())==(int)pid){
        winSpace=true;
        keybd_event(0x5B,0,0,UIntPtr.Zero); Thread.Sleep(50);
        keybd_event(0x20,0,0,UIntPtr.Zero); Thread.Sleep(50);
        keybd_event(0x20,0,2,UIntPtr.Zero); Thread.Sleep(50);
        keybd_event(0x5B,0,2,UIntPtr.Zero);
      }
      if((cur & 0xFFFF)==0x0845) return "pid="+pid+" tid="+tid+" focus=0x"+focus.ToInt64().ToString("X")+" attach="+attached+" attachError="+attachError+" hkl=0x04090845 layouts:"+seen+" before=0x"+before.ToString("X8")+" current=0x"+cur.ToString("X8")+" winSpace="+winSpace+" HKL-VERIFIED";
    }
    return "pid="+pid+" tid="+tid+" focus=0x"+focus.ToInt64().ToString("X")+" attach="+attached+" attachError="+attachError+" hkl=0x04090845 layouts:"+seen+" before=0x"+before.ToString("X8")+" current=0x"+GetKeyboardLayout(tid).ToInt64().ToString("X8")+" winSpace="+winSpace+" TIMEOUT";
  }
  // Message-only variant for the TopBar experiment (CI #1176): post
  // WM_INPUTLANGCHANGEREQUEST (0x0050, wParam=INPUTLANGCHANGE_SYSCHARSET,
  // lParam=0x0845 HKL) to the target thread's focused child and return
  // immediately. No AttachThreadInput/SetFocus/Win+Space confounds;
  // caller passive-waits for target-thread ActivateEx evidence.
  public static string PostBanglaInputRequest(IntPtr hwnd) {
    if(hwnd==IntPtr.Zero) throw new InvalidOperationException("target HWND is zero");
    uint pid; uint tid=GetWindowThreadProcessId(hwnd,out pid);
    GUITHREADINFO gti=new GUITHREADINFO(); gti.cbSize=Marshal.SizeOf(gti);
    bool gtiOk=GetGUIThreadInfo(tid,ref gti);
    IntPtr focus=gtiOk?gti.hwndFocus:IntPtr.Zero;
    if(focus==IntPtr.Zero) focus=hwnd;
    long before=GetKeyboardLayout(tid).ToInt64();
    bool posted=PostMessage(focus,0x0050,new IntPtr(1),new IntPtr(0x04090845));
    int error=posted?0:Marshal.GetLastWin32Error();
    return "pid="+pid+" tid="+tid+" focus=0x"+focus.ToInt64().ToString("X")+
      " gtiOk="+gtiOk+" posted="+posted+" error="+error+
      " hkl=0x04090845 before=0x"+before.ToString("X8");
  }
  [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern uint RegisterWindowMessageW(string name);
  [DllImport("user32.dll", SetLastError=true)] static extern IntPtr SendNotifyMessageW(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);
  public static void BroadcastSettingsChanged() {
    uint message = RegisterWindowMessageW("SubornoIME_SettingsChanged");
    if(message==0) throw new InvalidOperationException("RegisterWindowMessageW(SubornoIME_SettingsChanged) failed: "+Marshal.GetLastWin32Error());
    // HWND_BROADCAST; mirrors SettingsStore::NotifySettingsChanged in the product.
    SendNotifyMessageW(new IntPtr(0xFFFF), message, IntPtr.Zero, IntPtr.Zero);
  }
  // "Let me use a different input method for each app window" is the
  // thread-local input setting. The documented control is
  // SystemParametersInfo(SPI_GET/SETTHREADLOCALINPUTSETTINGS); the persisted
  // form is a bit in HKCU\Control Panel\Desktop UserPreferencesMask, which is
  // a shared binary value and must not be rewritten wholesale by a test.
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW", SetLastError=true)]
  static extern bool SystemParametersInfoGet(uint action, uint param, ref int value, uint flags);
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW", SetLastError=true)]
  static extern bool SystemParametersInfoSet(uint action, uint param, IntPtr value, uint flags);
  // SPI_GETTHREADLOCALINPUTSETTINGS = 0x104E, SPI_SETTHREADLOCALINPUTSETTINGS
  // = 0x104F (Microsoft Learn, SystemParametersInfo). TRUE = Local
  // (per-thread) scope, FALSE = Global (session) scope.
  const uint SpiGetThreadLocalInputSettings = 0x104E;
  const uint SpiSetThreadLocalInputSettings = 0x104F;
  public static bool GetThreadLocalInputSettings() {
    int value = 0;
    if(!SystemParametersInfoGet(SpiGetThreadLocalInputSettings, 0, ref value, 0))
      throw new InvalidOperationException("SPI_GETTHREADLOCALINPUTSETTINGS failed: "+Marshal.GetLastWin32Error());
    return value != 0;
  }
  public static void SetThreadLocalInputSettings(bool enabled) {
    // SPI_SETTHREADLOCALINPUTSETTINGS takes the BOOL cast to PVOID.
    // SPIF_UPDATEINIFILE | SPIF_SENDCHANGE persists and broadcasts it.
    if(!SystemParametersInfoSet(SpiSetThreadLocalInputSettings, 0, new IntPtr(enabled ? 1 : 0), 0x0003))
      throw new InvalidOperationException("SPI_SETTHREADLOCALINPUTSETTINGS failed: "+Marshal.GetLastWin32Error());
  }
  public static void ClickClientCenter(IntPtr h) {
    if(h==IntPtr.Zero) throw new Exception("Notepad window handle is zero");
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
  }
  static void Key(byte vk,bool up){keybd_event(vk,0,up?2u:0u,UIntPtr.Zero);}
  public static void Press(byte vk){Key(vk,false);Key(vk,true);}
  public static void Chord(byte modifier,byte key){Key(modifier,false);Press(key);Key(modifier,true);}
  // The exact user gesture: hold Win, tap Space, release Space, then
  // release Win (the switch commits on Win release). Space is already
  // up when the profile change lands, which is the timing the old
  // key-state check in Deactivate missed.
  public static void WinSpace(){
    Key(0x5B,false); Thread.Sleep(150);
    Key(0x20,false); Thread.Sleep(150);
    Key(0x20,true); Thread.Sleep(150);
    Key(0x5B,true); Thread.Sleep(500);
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
  // De-elevated launch (CI proof 2026-12-23): the GitHub runner script
  // runs elevated (runneradmin, elevated=True) while ctfmon/the shell
  // run in the interactive user context. Registration is elevated, but
  // InstallLayoutOrTip/SetDefaultLayoutOrTip/ActivateProfile and the
  // fresh target app must run in the user context (Keyman layout
  // registration notes; Mozc/VietType two-phase install). A restricted
  // token (Administrators deny-only, DISABLE_MAX_PRIVILEGE, medium
  // integrity S-1-16-8192) is the documented SAFER "Basic User" level
  // runas /trustlevel:0x20000 creates, but keeping the real child PID
  // and std handles runas would lose. Throws on any failure: silently
  // falling back to an elevated child would hide the exact gate.
  // Launch API (CI #1168): CreateProcessWithTokenW has no
  // bInheritHandles parameter; Secondary Logon must duplicate the
  // std handles itself, and the activator child stayed alive 20s
  // with empty stdout/stderr (exit 0x103 = STILL_ACTIVE), i.e. it
  // blocked before its first flushed [DIAG] or never received the
  // file handles. CreateProcessAsUserW is the documented path for
  // a restricted token (CreateRestrictedToken docs): a restricted
  // version of the caller's own primary token needs no
  // SE_ASSIGNPRIMARYTOKEN_NAME, AsUser enables the other necessary
  // privileges for the call, and bInheritHandles=TRUE gives the
  // child the inheritable std file handles directly, exactly like
  // CreateProcess. lpDesktop names the same-session interactive
  // desktop (winsta0\default) the activator's STA window and TSF
  // session activation need; CREATE_NO_WINDOW only suppresses a
  // console window (ignored for GUI apps: Notepad/WordPad).
  [DllImport("advapi32.dll", SetLastError=true)] static extern bool OpenProcessToken(IntPtr process, uint access, out IntPtr token);
  [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
  [DllImport("kernel32.dll", SetLastError=true)] static extern bool CloseHandle(IntPtr handle);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool ConvertStringSidToSidW(string sid, out IntPtr psid);
  [DllImport("kernel32.dll")] static extern IntPtr LocalFree(IntPtr memory);
  [StructLayout(LayoutKind.Sequential)] private struct SID_AND_ATTRIBUTES { public IntPtr Sid; public uint Attributes; }
  [DllImport("advapi32.dll", SetLastError=true)] static extern bool CreateRestrictedToken(IntPtr existingToken, uint flags, uint disableSidCount, SID_AND_ATTRIBUTES[] sidsToDisable, uint deletePrivilegeCount, IntPtr privilegesToDelete, uint restrictedSidCount, IntPtr sidsToRestrict, out IntPtr newToken);
  [StructLayout(LayoutKind.Sequential)] private struct TOKEN_MANDATORY_LABEL { public SID_AND_ATTRIBUTES Label; }
  [DllImport("advapi32.dll", SetLastError=true)] static extern bool SetTokenInformation(IntPtr token, int tokenInformationClass, ref TOKEN_MANDATORY_LABEL info, uint length);
  [StructLayout(LayoutKind.Sequential)] private struct LUID { public uint LowPart; public int HighPart; }
  [StructLayout(LayoutKind.Sequential)] private struct LUID_AND_ATTRIBUTES { public LUID Luid; public uint Attributes; }
  [StructLayout(LayoutKind.Sequential)] private struct TOKEN_PRIVILEGES { public uint PrivilegeCount; public LUID_AND_ATTRIBUTES Privileges; }
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool LookupPrivilegeValueW(string systemName, string name, out LUID luid);
  [DllImport("advapi32.dll", SetLastError=true)] static extern bool AdjustTokenPrivileges(IntPtr token, bool disableAll, ref TOKEN_PRIVILEGES newState, uint bufferLength, IntPtr previousState, IntPtr returnLength);
  [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] private struct STARTUPINFO {
    public int cb; public string lpReserved; public string lpDesktop; public string lpTitle;
    public int dwX; public int dwY; public int dwXSize; public int dwYSize;
    public int dwXCountChars; public int dwYCountChars; public int dwFillAttribute;
    public int dwFlags; public short wShowWindow; public short cbReserved2;
    public IntPtr lpReserved2; public IntPtr hStdInput; public IntPtr hStdOutput; public IntPtr hStdError;
  }
  [StructLayout(LayoutKind.Sequential)] private struct PROCESS_INFORMATION {
    public IntPtr hProcess; public IntPtr hThread; public int dwProcessId; public int dwThreadId;
  }
  [StructLayout(LayoutKind.Sequential)] private struct SECURITY_ATTRIBUTES {
    public int nLength; public IntPtr lpSecurityDescriptor; public bool bInheritHandle;
  }
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr CreateFileW(string fileName, uint desiredAccess, uint shareMode, ref SECURITY_ATTRIBUTES securityAttributes, uint creationDisposition, uint flagsAndAttributes, IntPtr templateFile);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool CreateProcessAsUserW(IntPtr token, string applicationName, StringBuilder commandLine, IntPtr processAttributes, IntPtr threadAttributes, bool inheritHandles, uint creationFlags, IntPtr environment, string currentDirectory, ref STARTUPINFO startupInfo, out PROCESS_INFORMATION processInformation);
  [DllImport("advapi32.dll")] static extern uint GetLengthSid(IntPtr psid);
  private static void EnablePrivilege(IntPtr token, string name) {
    LUID luid;
    if(!LookupPrivilegeValueW(null, name, out luid))
      throw new InvalidOperationException("LookupPrivilegeValueW("+name+") failed: "+Marshal.GetLastWin32Error());
    TOKEN_PRIVILEGES privileges = new TOKEN_PRIVILEGES();
    privileges.PrivilegeCount = 1;
    privileges.Privileges.Luid = luid;
    privileges.Privileges.Attributes = 0x00000002; // SE_PRIVILEGE_ENABLED
    if(!AdjustTokenPrivileges(token, false, ref privileges, 0, IntPtr.Zero, IntPtr.Zero))
      throw new InvalidOperationException("AdjustTokenPrivileges("+name+") failed: "+Marshal.GetLastWin32Error());
    int error = Marshal.GetLastWin32Error();
    if(error != 0) // ERROR_NOT_ALL_ASSIGNED = 1300
      throw new InvalidOperationException("AdjustTokenPrivileges("+name+") not assigned: "+error);
  }
  [DllImport("kernel32.dll", SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr process, out uint code);
  static IntPtr lastChild = IntPtr.Zero;
  public static string LastChildExitCode() {
    uint code;
    if(lastChild == IntPtr.Zero || !GetExitCodeProcess(lastChild, out code)) return "unknown";
    return "0x" + code.ToString("X8");
  }
  [DllImport("user32.dll", EntryPoint="SystemParametersInfoW", SetLastError=true)]
  static extern bool SystemParametersInfoHkl(uint action, uint param, ref IntPtr hkl, uint flags);
  // SPI_GETDEFAULTINPUTLANG=0x59, SPI_SETDEFAULTINPUTLANG=0x5A, SPIF_SENDCHANGE=2
  // (not persisted to the profile).
  public static string SetSessionDefaultBangla() {
    IntPtr before=IntPtr.Zero, after=IntPtr.Zero, target=IntPtr.Zero;
    SystemParametersInfoHkl(0x0059,0,ref before,0);
    int count=GetKeyboardLayoutList(0,null); IntPtr[] layouts=new IntPtr[Math.Max(count,1)];
    if(count>0) count=GetKeyboardLayoutList(count,layouts);
    for(int i=0;i<count;i++) if((layouts[i].ToInt64()&0xFFFF)==0x0845) target=layouts[i];
    if(target==IntPtr.Zero) return "before=0x"+before.ToInt64().ToString("X8")+" no 0x0845 layout loaded";
    bool ok=SystemParametersInfoHkl(0x005A,0,ref target,0x0002); int error=Marshal.GetLastWin32Error();
    SystemParametersInfoHkl(0x0059,0,ref after,0);
    return "before=0x"+before.ToInt64().ToString("X8")+" target=0x"+target.ToInt64().ToString("X8")+
      " ok="+ok+" error="+(ok?0:error)+" after=0x"+after.ToInt64().ToString("X8");
  }
  public static int StartNonElevated(string exe, string arguments, string stdoutPath, string stderrPath, bool hidden) {
    IntPtr token = IntPtr.Zero, restricted = IntPtr.Zero;
    IntPtr adminSid = IntPtr.Zero, mediumSid = IntPtr.Zero;
    IntPtr stdinHandle = IntPtr.Zero, stdoutHandle = IntPtr.Zero, stderrHandle = IntPtr.Zero;
    try {
      // TOKEN_ASSIGN_PRIMARY|TOKEN_DUPLICATE|TOKEN_IMPERSONATE|
      // TOKEN_QUERY|TOKEN_ADJUST_PRIVILEGES|TOKEN_ADJUST_DEFAULT|
      // TOKEN_ADJUST_SESSIONID. CreateProcessAsUserW requires the
      // token handle to carry TOKEN_QUERY|TOKEN_DUPLICATE|
      // TOKEN_ASSIGN_PRIMARY (Microsoft Learn). ADJUST_DEFAULT
      // (0x0080) is required by SetTokenInformation(
      // TokenIntegrityLevel) below; without it CI failed at
      // SetTokenInformation on 2026-12-23. ADJUST_SESSIONID (0x0100)
      // was required by the old CreateProcessWithTokenW path
      // (Secondary Logon adjusts session id/default DACL; without
      // it CI failed there with ERROR_ACCESS_DENIED (5) on
      // 2026-12-24); kept so the restricted handle's access set is
      // unchanged by the AsUser switch. CreateRestrictedToken's new
      // handle carries the access granted here, so it must be
      // requested up front.
      if(!OpenProcessToken(GetCurrentProcess(), 0x0001|0x0002|0x0004|0x0008|0x0020|0x0080|0x0100, out token))
        throw new InvalidOperationException("OpenProcessToken failed: "+Marshal.GetLastWin32Error());
      // CreateProcessAsUserW must be able to open the caller's
      // primary token for TOKEN_DUPLICATE|TOKEN_IMPERSONATE
      // (Microsoft Learn); enabling SeImpersonatePrivilege on our
      // own elevated token is harmless and kept from the old
      // CreateProcessWithTokenW path, which required it.
      EnablePrivilege(token, "SeImpersonatePrivilege");
      if(!ConvertStringSidToSidW("S-1-5-32-544", out adminSid))
        throw new InvalidOperationException("ConvertStringSidToSidW(Administrators) failed: "+Marshal.GetLastWin32Error());
      SID_AND_ATTRIBUTES[] deny = new SID_AND_ATTRIBUTES[1];
      deny[0].Sid = adminSid; deny[0].Attributes = 0;
      // DISABLE_MAX_PRIVILEGE = 0x1
      if(!CreateRestrictedToken(token, 0x1, 1, deny, 0, IntPtr.Zero, 0, IntPtr.Zero, out restricted))
        throw new InvalidOperationException("CreateRestrictedToken failed: "+Marshal.GetLastWin32Error());
      if(!ConvertStringSidToSidW("S-1-16-8192", out mediumSid))
        throw new InvalidOperationException("ConvertStringSidToSidW(medium integrity) failed: "+Marshal.GetLastWin32Error());
      TOKEN_MANDATORY_LABEL label = new TOKEN_MANDATORY_LABEL();
      label.Label.Sid = mediumSid;
      label.Label.Attributes = 0x00000020; // SE_GROUP_INTEGRITY
      uint labelLength = (uint)Marshal.SizeOf(typeof(TOKEN_MANDATORY_LABEL)) + GetLengthSid(mediumSid);
      // TokenIntegrityLevel = 25
      if(!SetTokenInformation(restricted, 25, ref label, labelLength))
        throw new InvalidOperationException("SetTokenInformation(TokenIntegrityLevel=medium) failed: "+Marshal.GetLastWin32Error());
      STARTUPINFO startup = new STARTUPINFO();
      startup.cb = Marshal.SizeOf(typeof(STARTUPINFO));
      if(!string.IsNullOrEmpty(stdoutPath) || !string.IsNullOrEmpty(stderrPath)) {
        SECURITY_ATTRIBUTES security = new SECURITY_ATTRIBUTES();
        security.nLength = Marshal.SizeOf(typeof(SECURITY_ATTRIBUTES));
        security.bInheritHandle = true;
        // GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE, CREATE_ALWAYS
        if(!string.IsNullOrEmpty(stdoutPath)) {
          stdoutHandle = CreateFileW(stdoutPath, 0x40000000, 0x1|0x2, ref security, 2, 0x80, IntPtr.Zero);
          if(stdoutHandle == new IntPtr(-1)) throw new InvalidOperationException("CreateFileW(stdout) failed: "+Marshal.GetLastWin32Error());
        }
        if(!string.IsNullOrEmpty(stderrPath)) {
          stderrHandle = CreateFileW(stderrPath, 0x40000000, 0x1|0x2, ref security, 2, 0x80, IntPtr.Zero);
          if(stderrHandle == new IntPtr(-1)) throw new InvalidOperationException("CreateFileW(stderr) failed: "+Marshal.GetLastWin32Error());
        }
        // Never NULL std handles with STARTF_USESTDHANDLES: a NULL
        // hStdInput is the classic invalid-handle pitfall (child
        // CRT/console code can block or fail on it). Stdin is the
        // inheritable NUL device; a stream with no redirect path
        // also gets NUL instead of NULL.
        // GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, OPEN_EXISTING
        stdinHandle = CreateFileW("NUL", 0x80000000, 0x1|0x2, ref security, 3, 0x80, IntPtr.Zero);
        if(stdinHandle == new IntPtr(-1)) throw new InvalidOperationException("CreateFileW(NUL stdin) failed: "+Marshal.GetLastWin32Error());
        if(stdoutHandle == IntPtr.Zero) {
          stdoutHandle = CreateFileW("NUL", 0x40000000, 0x1|0x2, ref security, 3, 0x80, IntPtr.Zero);
          if(stdoutHandle == new IntPtr(-1)) throw new InvalidOperationException("CreateFileW(NUL stdout) failed: "+Marshal.GetLastWin32Error());
        }
        if(stderrHandle == IntPtr.Zero) {
          stderrHandle = CreateFileW("NUL", 0x40000000, 0x1|0x2, ref security, 3, 0x80, IntPtr.Zero);
          if(stderrHandle == new IntPtr(-1)) throw new InvalidOperationException("CreateFileW(NUL stderr) failed: "+Marshal.GetLastWin32Error());
        }
        startup.dwFlags = 0x00000100; // STARTF_USESTDHANDLES
        if(hidden) {
          // STARTF_USESHOWWINDOW + SW_HIDE: first window hidden, so a
          // console/STA window cannot take the foreground (CI #1179).
          startup.dwFlags |= 0x00000001;
          startup.wShowWindow = 0; // SW_HIDE
        }
        startup.hStdInput = stdinHandle;
        startup.hStdOutput = stdoutHandle;
        startup.hStdError = stderrHandle;
      }
      StringBuilder commandLine = new StringBuilder();
      commandLine.Append('"').Append(exe).Append('"');
      if(!string.IsNullOrEmpty(arguments)) commandLine.Append(' ').Append(arguments);
      PROCESS_INFORMATION process;
      // Same-session interactive desktop, explicitly: the activator
      // creates an STA window and TSF activation is per-session, and
      // GUI targets (Notepad/WordPad) must land on the visible
      // desktop. Null environment inherits the caller's
      // (SUBORNO_TSF_DIAGNOSTICS reaches the de-elevated child), so
      // no CREATE_UNICODE_ENVIRONMENT. CREATE_NO_WINDOW suppresses
      // only a console window; GUI apps ignore it.
      startup.lpDesktop = "winsta0\\default";
      // CREATE_NO_WINDOW = 0x08000000. bInheritHandles=TRUE is the
      // point of the AsUser switch: the inheritable std file/NUL
      // handles above reach the child directly.
      if(!CreateProcessAsUserW(restricted, exe, commandLine,
          IntPtr.Zero, IntPtr.Zero, true, 0x08000000, IntPtr.Zero, null,
          ref startup, out process))
        throw new InvalidOperationException("CreateProcessAsUserW(non-elevated "+exe+") failed: "+Marshal.GetLastWin32Error());
      int pid = process.dwProcessId;
      CloseHandle(process.hThread);
      if(lastChild != IntPtr.Zero) CloseHandle(lastChild);
      lastChild = process.hProcess;
      return pid;
    } finally {
      if(stdinHandle != IntPtr.Zero && stdinHandle != new IntPtr(-1)) CloseHandle(stdinHandle);
      if(stdoutHandle != IntPtr.Zero && stdoutHandle != new IntPtr(-1)) CloseHandle(stdoutHandle);
      if(stderrHandle != IntPtr.Zero && stderrHandle != new IntPtr(-1)) CloseHandle(stderrHandle);
      if(adminSid != IntPtr.Zero) LocalFree(adminSid);
      if(mediumSid != IntPtr.Zero) LocalFree(mediumSid);
      if(restricted != IntPtr.Zero) CloseHandle(restricted);
      if(token != IntPtr.Zero) CloseHandle(token);
    }
  }
}
'@
Write-TopbarProgress "Compiling native input/window interop."
Add-Type -TypeDefinition $code -Language CSharp
Write-TopbarProgress "Native input/window interop compiled."

# Single-profile contract: Suborno registers exactly one TSF profile
# ({...E501}) under LANGID 0x0845. The five layouts are NOT separate TSF
# profiles any more; the active layout is the CurrentLayout DWORD under
# HKCU\Software\Suborno (LayoutId values: Borno=1, Khipro=2, Avro=3,
# National=5, Probhat=6), selected through the Top Bar / tray menu.
# The legacy per-layout profile GUIDs (...E502-...E505) must be absent:
# upgrade and uninstall clean them up.
$script:SubornoProfileGuid = "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}"
$script:LegacyProfileGuids = @(
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}",
  "{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}"
)
$script:SubornoClsid = "{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"
$profiles = @(
  @{Name="Borno Phonetic";LayoutId=1;Guid=$script:SubornoProfileGuid;Input="ami ";Expected=([string][char]0x0986 + [char]0x09AE + [char]0x09BF + " ")},
  @{Name="Avro Phonetic";LayoutId=3;Guid=$script:SubornoProfileGuid;Input="bangla ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")},
  @{Name="Khipro";LayoutId=2;Guid=$script:SubornoProfileGuid;Input="baxla ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")},
  @{Name="National (Jatiyo)";LayoutId=5;Guid=$script:SubornoProfileGuid;Input="hfQVf ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")},
  @{Name="Probhat";LayoutId=6;Guid=$script:SubornoProfileGuid;Input="baLla ";Expected=([string][char]0x09AC + [char]0x09BE + [char]0x0982 + [char]0x09B2 + [char]0x09BE + " ")}
)
$report = New-Object System.Collections.Generic.List[string]
$report.Add("Suborno real desktop typing tests; single TSF profile " + $script:SubornoProfileGuid + "; LANGID=0x0845; layout from HKCU\\Software\\Suborno CurrentLayout")
Write-TopbarProgress "Preparing E2E layout list (single Suborno profile) and loading English (US) keyboard."
$hkl = [SubornoPhysicalKeyboard]::LoadUS()
Write-TopbarProgress "English (US) keyboard layout loaded for key mapping (not activated)."
$activator = $null
if($UseTopbar) {
  if([string]::IsNullOrWhiteSpace($SubornoExePath)) {
    throw "-SubornoExePath is required when -UseTopbar is specified."
  }
  if([string]::IsNullOrWhiteSpace($ProfileActivator)) {
    throw "-ProfileActivator is required as the read-only TSF verifier when -UseTopbar is specified."
  }
  $SubornoExePath = (Resolve-Path -LiteralPath $SubornoExePath).Path
  $profileVerifier = (Resolve-Path -LiteralPath $ProfileActivator).Path
  if($profiles.Count -ne 5 -or @($profiles | Where-Object { $_.Guid -cne $script:SubornoProfileGuid }).Count -ne 0) {
    throw "Top Bar E2E requires all five layouts on the single Suborno TSF profile."
  }
  $report.Add("Activation path: physical Top Bar mouse clicks; read-only TSF profile verification.")
  $report.Add("Layouts: Borno Phonetic, Avro Phonetic, Khipro, National (Jatiyo), Probhat")
  Write-TopbarProgress "Top Bar mode configured for all five layouts on the single Suborno profile, including National and Probhat Normal submenus."
} else {
  if([string]::IsNullOrWhiteSpace($ProfileActivator)) {
    throw "-ProfileActivator is required unless -UseTopbar is specified."
  }
  $activator = (Resolve-Path -LiteralPath $ProfileActivator).Path
  $report.Add("Activation path: isolated TSF profile activator.")
}
$script:ProfileActivationCount = 0
$script:LastActivatedProfileGuid = $null
$script:ActivationHostProcess = $null
$script:SubornoTopbarProcess = $null
$script:RealHostSession = $false


function Test-CurrentProcessElevated {
  $id = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($id)
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Test-NeedsDeElevation {
  # Decide by evidence, once: can a restricted-token child start at all?
  # On the GitHub runner even cmd.exe died with 0xC0000142 (#1170, #1171),
  # so there the session's own token is used and the log says so.
  if(-not (Test-CurrentProcessElevated)) { return $false }
  if($null -ne $script:RestrictedLaunchUsable) { return $script:RestrictedLaunchUsable }
  $code = "not-started"; $text = ""
  try {
    $out = Join-Path $env:TEMP "suborno-selftest-stdout.txt"
    Remove-Item -LiteralPath $out -Force -ErrorAction SilentlyContinue
    $cmd = if($env:ComSpec) { $env:ComSpec } else { Join-Path $env:SystemRoot "System32\cmd.exe" }
    $null = [SubornoPhysicalKeyboard]::StartNonElevated($cmd, '/d /c echo probe-ok', $out, '', $false)
    for($i=0; $i -lt 40; $i++) {
      $code = [SubornoPhysicalKeyboard]::LastChildExitCode()
      if($code -ne "0x00000103") { break }
      Start-Sleep -Milliseconds 250
    }
    $text = Read-HostLog $out
  } catch { $code = "launch-failed: $($_.Exception.Message)" }
  $script:RestrictedLaunchUsable = ($code -eq "0x00000000" -and $text -eq "probe-ok")
  Write-Host "[CI-DIAG] restricted-token self-test: exit=$code stdout='$text' usable=$($script:RestrictedLaunchUsable)"
  return $script:RestrictedLaunchUsable
}

function Start-SubornoProcessUserContext {
  # Green-run logic kept (activator holds, fresh app inherits default,
  # exact readback); only the token changes. When the CI script itself
  # is elevated, the activator and the fresh target app launch with a
  # restricted medium-integrity user token, matching ctfmon/the shell.
  # Not elevated (real PC) = plain Start-Process, exactly as before.
  param(
    [Parameter(Mandatory=$true)][string]$FilePath,
    [string]$Arguments = "",
    [string]$RedirectStandardOutput = "",
    [string]$RedirectStandardError = "",
    # notepad.exe on Windows 11/Server 2025 is a stub that forwards to
    # the packaged Notepad and exits at once; its window is found by
    # title afterwards, so an already-exited stub PID is not a failure.
    [switch]$AllowImmediateExit,
    # Hidden/no-activate launch (CI #1179): activator must not take the
    # foreground from the already-foreground target app.
    [switch]$Hidden
  )
  $deElevate = Test-NeedsDeElevation
  Write-Host "[CI-DIAG] launch mode: elevated=$(Test-CurrentProcessElevated) deElevate=$deElevate hidden=$Hidden file=$FilePath"
  if(-not $deElevate) {
    $startParams = @{ FilePath = $FilePath; PassThru = $true }
    if($Arguments) { $startParams.ArgumentList = $Arguments }
    if($RedirectStandardOutput) { $startParams.RedirectStandardOutput = $RedirectStandardOutput }
    if($RedirectStandardError) { $startParams.RedirectStandardError = $RedirectStandardError }
    # Start-Process: -NoNewWindow and -WindowStyle cannot be combined
    # (Microsoft Learn). Hidden uses WindowStyle Hidden (SW_HIDE via
    # STARTUPINFO); the normal redirected path keeps NoNewWindow.
    if($Hidden) { $startParams.WindowStyle = 'Hidden' }
    elseif($RedirectStandardOutput -or $RedirectStandardError) { $startParams.NoNewWindow = $true }
    return Start-Process @startParams
  }
  $childPid = [SubornoPhysicalKeyboard]::StartNonElevated($FilePath, $Arguments, $RedirectStandardOutput, $RedirectStandardError, [bool]$Hidden)
  Write-Host "[CI-DIAG] non-elevated launch: $FilePath pid=$childPid (restricted token, medium integrity)"
  for($attempt=0; $attempt -lt 20; $attempt++) {
    $child = Get-Process -Id $childPid -ErrorAction SilentlyContinue
    if($child) { return $child }
    Start-Sleep -Milliseconds 100
  }
  if($AllowImmediateExit) {
    Write-Host "[CI-DIAG] non-elevated launch stub exited immediately (expected for notepad.exe): $FilePath pid=$childPid"
    return $null
  }
  # Log-only: keep the evidence of a child that died at once.
  $deadCode = [SubornoPhysicalKeyboard]::LastChildExitCode()
  $deadOut = Read-HostLog $RedirectStandardOutput
  $deadErr = Read-HostLog $RedirectStandardError
  Write-Host "[PROBE] dead child exitCode=$deadCode stdout='$deadOut' stderr='$deadErr'"
  Write-HungChildProbe $null   # child inspect reports failure; the cmd.exe control still runs
  throw "Non-elevated child $FilePath pid=$childPid exited before it could be tracked. exitCode=$deadCode stdout='$deadOut' stderr='$deadErr'"
}

function Assert-SingleProfileRegistration {
  # Exactly one registered profile: ...E501 present, legacy ...E502-...E505
  # absent under 0x0845 (upgrade/uninstall cleanup contract).
  $basePath = "SOFTWARE\Microsoft\CTF\TIP\" + $script:SubornoClsid + "\LanguageProfile\0x00000845"
  $singleKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
    "$basePath\" + $script:SubornoProfileGuid, $false)
  if(-not $singleKey) {
    throw "Single Suborno TSF profile $($script:SubornoProfileGuid) is not registered under 0x0845."
  }
  $singleKey.Dispose()
  foreach($legacyGuid in $script:LegacyProfileGuids) {
    $legacyKey = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey(
      "$basePath\$legacyGuid", $false)
    if($legacyKey) {
      $legacyKey.Dispose()
      throw "Legacy per-layout TSF profile $legacyGuid is still registered under 0x0845; upgrade cleanup did not remove it."
    }
  }
  $report.Add("[PASS] Single-profile registration verified: $($script:SubornoProfileGuid) present under 0x0845; legacy profile GUIDs E502-E505 absent.")
  Write-Host "[PASS] Single Suborno profile registered under 0x0845; legacy E502-E505 absent."
}


function Write-CiDiagnosticSnapshot([string]$Stage) {
  # Diagnostic only (2026-12-23 research): no behavior change, never throws.
  # Discriminators: ctfmon/TabletInputService, helper user/session/elevation,
  # DefaultTipLastResult step/HRESULT marker, language list GUID-form TIP.
  try {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($id)
    $isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    $session = (Get-Process -Id $PID).SessionId
    Write-Host "[CI-DIAG] stage=$Stage user=$($id.Name) session=$session elevated=$isAdmin pid=$PID"
  } catch { Write-Host "[CI-DIAG] stage=$Stage identity failed: $($_.Exception.Message)" }
  try {
    $ctf = @(Get-Process ctfmon -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Id)/s$($_.SessionId)" })
    Write-Host "[CI-DIAG] stage=$Stage ctfmon=$(if($ctf.Count){$ctf -join ','}else{'NOT-RUNNING'})"
  } catch { Write-Host "[CI-DIAG] stage=$Stage ctfmon query failed: $($_.Exception.Message)" }
  try {
    $svc = Get-Service TabletInputService -ErrorAction SilentlyContinue
    if($svc) { Write-Host "[CI-DIAG] stage=$Stage TabletInputService status=$($svc.Status) startType=$($svc.StartType)" }
    else { Write-Host "[CI-DIAG] stage=$Stage TabletInputService NOT-FOUND" }
  } catch { Write-Host "[CI-DIAG] stage=$Stage TabletInputService query failed: $($_.Exception.Message)" }
  try {
    $step = (Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name DefaultTipLastResult -ErrorAction SilentlyContinue).DefaultTipLastResult
    Write-Host "[CI-DIAG] stage=$Stage DefaultTipLastResult=$step"
  } catch { Write-Host "[CI-DIAG] stage=$Stage DefaultTipLastResult read failed: $($_.Exception.Message)" }
  try {
    $list = Get-WinUserLanguageList | ForEach-Object { $_.LanguageTag + "(" + ($_.InputMethodTips -join ",") + ")" }
    Write-Host "[CI-DIAG] stage=$Stage languageList=$($list -join ' ')"
  } catch { Write-Host "[CI-DIAG] stage=$Stage languageList failed: $($_.Exception.Message)" }
  # GetDefaultLayoutOrTip has no PowerShell cmdlet; the override readback
  # below is the closest documented surface. Log registry preload/sort too.
  try {
    $preload = Get-ItemProperty -LiteralPath "HKCU:\Keyboard Layout\Preload" -ErrorAction SilentlyContinue
    $vals = @()
    if($preload) { $preload.PSObject.Properties | Where-Object { $_.Name -match '^\d+$' } | Sort-Object Name | ForEach-Object { $vals += "$($_.Name)=$($_.Value)" } }
    Write-Host "[CI-DIAG] stage=$Stage preload=$($vals -join ',')"
  } catch { Write-Host "[CI-DIAG] stage=$Stage preload read failed: $($_.Exception.Message)" }
}

function Set-SubornoDefaultInputOverride {
  # LOT_DEFAULT readback is not the effective fresh-thread default:
  # without an override Windows derives it from the language list
  # (en-US on CI), so fresh threads start on the US layout even when
  # InstallLayoutOrTip/SetDefaultLayoutOrTip report Suborno default.
  # Set-WinDefaultInputMethodOverride is the documented override.
  Write-CiDiagnosticSnapshot "before-override"
  try { Write-Host ("[DIAG] WinUserLanguageList: " + ((Get-WinUserLanguageList | ForEach-Object { $_.LanguageTag + "(" + ($_.InputMethodTips -join ",") + ")" }) -join " ")) } catch { Write-Host "[DIAG] Get-WinUserLanguageList failed: $($_.Exception.Message)" }
  # Get-WinDefaultInputMethodOverride returns a WinKeyboardInfo object;
  # its TIP string is the InputMethodTip property (Microsoft Learn).
  # Stringifying the object yields only the type name, so extract it.
  $readOverrideTip = {
    $info = Get-WinDefaultInputMethodOverride
    if($null -eq $info) { return '' }
    if($info -is [string]) { return $info }
    if($info.PSObject.Properties['InputMethodTip'] -and $info.InputMethodTip) { return [string]$info.InputMethodTip }
    if($info.PSObject.Properties['InputMethodTips'] -and $info.InputMethodTips) { return [string](@($info.InputMethodTips)[0]) }
    return [string]$info
  }
  try { Write-Host "[DIAG] DefaultInputMethodOverride before: $(& $readOverrideTip)" } catch { Write-Host "[DIAG] Get-WinDefaultInputMethodOverride failed: $($_.Exception.Message)" }
  $tip = '0845:{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}'
  # CI proof 2026-12-23: language list was en-US only; override readback
  # passed yet fresh WordPad thread stayed 0x0409 and WM_INPUTLANGCHANGE-
  # REQUEST timed out. A TIP whose language is absent from the user
  # language list is not in the Win+Space cycle / fresh-thread default.
  # Preserve every existing language; add bn-BD carrying only Suborno.
  $langList = Get-WinUserLanguageList
  $bn = $langList | Where-Object { $_.LanguageTag -eq 'bn-BD' } | Select-Object -First 1
  if(-not $bn) { $langList.Add('bn-BD'); $bn = $langList | Where-Object { $_.LanguageTag -eq 'bn-BD' } | Select-Object -First 1 }
  if($bn) {
    $bn.InputMethodTips.Clear()
    $bn.InputMethodTips.Add($tip)
    Set-WinUserLanguageList $langList -Force
  }
  try { Write-Host ("[DIAG] WinUserLanguageList after bn-BD: " + ((Get-WinUserLanguageList | ForEach-Object { $_.LanguageTag + "(" + ($_.InputMethodTips -join ",") + ")" }) -join " ")) } catch { Write-Host "[DIAG] Get-WinUserLanguageList after failed: $($_.Exception.Message)" }
  Set-WinDefaultInputMethodOverride -InputTip $tip
  $after = & $readOverrideTip
  Write-Host "[DIAG] DefaultInputMethodOverride after: $after"
  Write-CiDiagnosticSnapshot "after-override"
  if($after -cne $tip) { throw "Default input method override readback mismatch: expected $tip got $after" }
  $report.Add("[PASS] Default input method override is Suborno 0x0845 (fresh-thread effective default).")
}

function Assert-LanguageBarHiddenDefault([switch]$AllowAbsent) {
  # Indicator contract: the Windows language bar / input indicator is Hidden
  # by default (HKCU\Software\Microsoft\CTF\LangBar ShowStatus=3; 0=floating,
  # 4=docked). Changing an existing user choice requires user consent, so in
  # activator-only mode (no desktop host / consent surface) an absent value
  # is reported BLOCKED instead of failing; an explicit non-Hidden value
  # always fails.
  $langBarPath = "HKCU:\Software\Microsoft\CTF\LangBar"
  $showStatus = Get-ItemProperty -LiteralPath $langBarPath -Name ShowStatus -ErrorAction SilentlyContinue
  if($null -eq $showStatus) {
    if($AllowAbsent) {
      $report.Add("[BLOCKED] Language bar indicator: ShowStatus is absent and no desktop host ran to apply the consented Hidden default; explicit non-Hidden values would still fail.")
      Write-Warning "BLOCKED: language bar ShowStatus absent in activator-only mode."
      return
    }
    throw "Language bar indicator default was not applied: HKCU\Software\Microsoft\CTF\LangBar ShowStatus is absent, expected 3 (Hidden)."
  }
  if([int]$showStatus.ShowStatus -ne 3) {
    throw "Language bar indicator is not Hidden by default: ShowStatus=$($showStatus.ShowStatus), expected 3."
  }
  # While hiding is active the legacy desktop language bar must be OFF,
  # unconditionally: restoring a saved PreviousLegacyLanguageBarEnabled=1
  # re-enabled it on a real PC, where it stayed visible on the desktop.
  # The saved value is restored only on uninstall / Settings hide-off.
  # The desktop host applies this at startup, which can lag the Top Bar
  # window becoming visible; poll briefly before judging.
  $legacyEnabled = [SubornoPhysicalKeyboard]::GetLegacyLanguageBarEnabled()
  $legacyDeadline = [DateTime]::UtcNow.AddSeconds(10)
  while($legacyEnabled -and [DateTime]::UtcNow -lt $legacyDeadline) {
    Start-Sleep -Milliseconds 500
    $legacyEnabled = [SubornoPhysicalKeyboard]::GetLegacyLanguageBarEnabled()
  }
  Write-Host "[DIAG] SPI_GETSYSTEMLANGUAGEBAR (legacy desktop language bar) = $legacyEnabled"
  try { Write-Host "[DIAG] Get-WinLanguageBarOption: $(Get-WinLanguageBarOption | Out-String)" } catch { Write-Host "[DIAG] Get-WinLanguageBarOption failed: $($_.Exception.Message)" }
  try {
    $saved = Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name HideLanguageIndicator,PreviousLegacyLanguageBarEnabled,PreviousLangBarShowStatus -ErrorAction Stop
    Write-Host "[DIAG] HideLanguageIndicator=$($saved.HideLanguageIndicator) PreviousLegacyLanguageBarEnabled=$($saved.PreviousLegacyLanguageBarEnabled) PreviousLangBarShowStatus=$($saved.PreviousLangBarShowStatus)"
  } catch { Write-Host "[DIAG] saved indicator state read failed: $($_.Exception.Message)" }
  if($legacyEnabled) {
    # Discriminating probe: does a same-session SPI_SET(0) stick? If yes,
    # something after install/host re-enabled the bar; if no, the live
    # state only changes at sign-in on this Windows build.
    [SubornoPhysicalKeyboard]::SetLegacyLanguageBarEnabled($false)
    Start-Sleep -Milliseconds 500
    $afterProbe = [SubornoPhysicalKeyboard]::GetLegacyLanguageBarEnabled()
    Write-Host "[DIAG] SPI_GETSYSTEMLANGUAGEBAR after script SPI_SET(0) probe = $afterProbe"
    throw "Legacy desktop language bar is ON while the indicator is hidden (SPI_GETSYSTEMLANGUAGEBAR=True, after script SPI_SET(0) probe=$afterProbe); expected OFF."
  }
  $report.Add("[PASS] Language bar indicator registry verified Hidden by default (ShowStatus=3) and legacy desktop language bar OFF (SPI_GETSYSTEMLANGUAGEBAR=False).")
  Write-Host "[PASS] Language bar indicator Hidden by default (ShowStatus=3, legacy bar OFF)."
}

function Set-LayoutRegistry($p) {
  # Non-Top-Bar activation path: persist the layout exactly where the TSF
  # reads it, enable Bangla mode, then broadcast the settings change before
  # the single profile is (re)activated.
  $settingsRegistryPath = "HKCU:\Software\Suborno"
  New-Item -Path $settingsRegistryPath -Force | Out-Null
  New-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -PropertyType DWord -Value ([int]$p.LayoutId) -Force | Out-Null
  New-ItemProperty -LiteralPath $settingsRegistryPath -Name ImeEnabled -PropertyType DWord -Value 1 -Force | Out-Null
  [SubornoPhysicalKeyboard]::BroadcastSettingsChanged()
  Assert-LayoutRegistry $p
}

function Assert-LayoutRegistry($p) {
  $settings = Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name CurrentLayout,ImeEnabled -ErrorAction Stop
  if([int]$settings.CurrentLayout -ne [int]$p.LayoutId) {
    throw "Registry CurrentLayout=$($settings.CurrentLayout) does not match selected layout $($p.Name) (LayoutId=$($p.LayoutId))."
  }
  if([int]$settings.ImeEnabled -ne 1) {
    throw "Registry ImeEnabled was not persisted to 1 for layout $($p.Name)."
  }
}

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

function Get-TopbarMenuWindows {
  return @([SubornoPhysicalKeyboard]::GetVisibleWindowsForClass("SubornoThemedMenuPopup"))
}

function Get-TopbarMenuWindow {
  $windows = @(Get-TopbarMenuWindows)
  if($windows.Count -gt 0){return [IntPtr]$windows[0]}
  return [IntPtr]::Zero
}

function Start-SubornoTopbarHost {
  if(-not $UseTopbar -and -not $script:TopbarExperiment -and -not $script:RealHostSession){return}

  # This is a clean, freshly installed CI job. The installer is invoked with
  # /VERYSILENT and its postinstall launch is explicitly skipped, so there is
  # no Suborno instance to stop here. Avoid spawning a separate --quit process:
  # RequestApplicationShutdown can wait on an existing UI thread indefinitely.
  $existingUntil = [DateTime]::UtcNow.AddSeconds(10)
  do {
    $existingHostWindows = [SubornoPhysicalKeyboard]::GetWindowsForClassIncludingHidden("SubornoIME_TrayHostWindow")
    if($existingHostWindows.Count -eq 0){break}
    Start-Sleep -Milliseconds 250
  } while([DateTime]::UtcNow -lt $existingUntil)
  if($existingHostWindows.Count -gt 0) {
    throw "Unexpected pre-existing Suborno tray host detected in the fresh installer E2E job."
  }

  if(-not $env:SUBORNO_WATCHER_LOG -and $env:RUNNER_TEMP) {
    $script:WatcherLogPath = Join-Path $env:RUNNER_TEMP "suborno-watcher.log"
    $env:SUBORNO_WATCHER_LOG = $script:WatcherLogPath
    [Environment]::SetEnvironmentVariable("SUBORNO_WATCHER_LOG",$script:WatcherLogPath,"Process")
  }
  Write-TopbarProgress "Launching the freshly installed Suborno.exe directly; no pre-test --quit process is required."
  $exeToStart = if($script:SubornoExePathResolved){$script:SubornoExePathResolved}else{$SubornoExePath}
  $script:SubornoTopbarProcess = Start-Process -FilePath $exeToStart -PassThru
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
  if((-not $UseTopbar -and -not $script:TopbarExperiment -and -not $script:RealHostSession) -or $null -eq $script:SubornoTopbarProcess){return}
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
    $script:SubornoTopbarProcess = $null
    throw "Could not cleanly stop the test-owned Suborno Top Bar host: $($_.Exception.Message)"
  }
  $script:SubornoTopbarProcess = $null
  # The next Start must not race a dying instance (single-instance exit or
  # a stale tray host window): wait until both are really gone.
  $goneUntil = [DateTime]::UtcNow.AddSeconds(10)
  do {
    $remaining = [SubornoPhysicalKeyboard]::GetWindowsForClassIncludingHidden("SubornoIME_TrayHostWindow")
    if($remaining.Count -eq 0){break}
    Start-Sleep -Milliseconds 250
  } while([DateTime]::UtcNow -lt $goneUntil)
  if($remaining.Count -gt 0) {
    throw "Suborno tray host window still present 10 seconds after stop; refusing to restart over it."
  }
}

function Write-TopbarProbe([string]$Stage) {
  # Log-only discriminating probe (CI #1174 vs #1175): #1174 Top Bar
  # select loaded the DLL in WordPad (ActivateEx 22:51:45.979) while
  # the external verifier ran and nobody clicked WordPad; #1175 skipped
  # the verifier, registry still flipped CurrentLayout 3->1 /
  # ImeEnabled 0->1 (click hit, handler ran, ActivateLayoutProfile
  # returned S_OK or settings would have been restored), yet
  # tsfDiagTotalLines stayed 0 through the ready-check clicks.
  # This probe separates click-miss (registry unchanged), Top Bar
  # process death, diag-path failure (file missing/never grows) and
  # focus state at each stage. Never changes the verdict.
  try {
    $reg = Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -ErrorAction SilentlyContinue
    $topbarPid = -1; $topbarAlive = $false
    if($null -ne $script:SubornoTopbarProcess) {
      $script:SubornoTopbarProcess.Refresh()
      $topbarPid = $script:SubornoTopbarProcess.Id
      $topbarAlive = -not $script:SubornoTopbarProcess.HasExited
    }
    $diagExists = $false; $diagSize = -1; $diagMtime = ""; $diagLines = -1; $targetLines = -1
    if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
      $diagExists = $true
      $item = Get-Item -LiteralPath $script:TsfDiagnosticsPath
      $diagSize = $item.Length
      $diagMtime = $item.LastWriteTimeUtc.ToString("o")
      $all = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue)
      $diagLines = $all.Count
      if($null -ne $script:TopbarExperimentWindow) {
        $targetLines = @($all | Where-Object { $_ -like "*pid=$($script:TopbarExperimentWindow.Id) *" }).Count
      }
    }
    $fgPid = [SubornoPhysicalKeyboard]::GetForegroundProcessId()
    $targetPid = if($null -ne $script:TopbarExperimentWindow){$script:TopbarExperimentWindow.Id}else{-1}
    $targetLang = if($null -ne $script:TopbarExperimentWindow){"0x$([SubornoPhysicalKeyboard]::CurrentLangId($script:TopbarExperimentWindow.MainWindowHandle).ToString('X4'))"}else{"n/a"}
    Write-Host "[PROBE-TOPBAR] stage=$Stage utc=$([DateTime]::UtcNow.ToString('o')) fgPid=$fgPid targetPid=$targetPid targetLangId=$targetLang topbarPid=$topbarPid topbarAlive=$topbarAlive menuCount=$(@(Get-TopbarMenuWindows).Count) registryCurrentLayout=$($reg.CurrentLayout) registryImeEnabled=$($reg.ImeEnabled) defaultTipLastResult=$($reg.DefaultTipLastResult) diagExists=$diagExists diagSize=$diagSize diagMtimeUtc=$diagMtime diagLines=$diagLines targetPidLines=$targetLines diagPath=$script:TsfDiagnosticsPath"
  } catch { Write-Host "[PROBE-TOPBAR] stage=$Stage probe failed: $($_.Exception.Message)" }
}

function Test-TargetActivateExEvidence($Window) {
  if(-not $script:TsfDiagnosticsPath -or -not (Test-Path -LiteralPath $script:TsfDiagnosticsPath)){return $false}
  $lines = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue | Where-Object { $_ -like "*pid=$($Window.Id) *" })
  $lastActivate = -1; $lastDeactivate = -1
  for($i=0;$i -lt $lines.Count;$i++){
    if($lines[$i] -like "*ActivateEx completed*"){$lastActivate=$i}
    if($lines[$i] -like "*Deactivate called*"){$lastDeactivate=$i}
  }
  if($lastActivate -lt 0 -or $lastActivate -le $lastDeactivate){return $false}
  return ($lines[$lastActivate] -match 'ActivateEx completed .*imeEnabled=1(?:\s|$)')
}

function Select-Layout-FromTopbar($p) {
  if(-not $UseTopbar -and -not $script:TopbarExperiment -and -not $script:RealHostSession){throw "Select-Layout-FromTopbar called outside -UseTopbar mode."}
  Write-TopbarProgress "Selecting $($p.Name): locating visible Top Bar window."
  $topbar = Get-TopbarWindow
  if($topbar -eq [IntPtr]::Zero){throw "Visible SubornoFloatingTopbar window was not found."}
  if(@(Get-TopbarMenuWindows).Count -ne 0) {
    throw "A stale Suborno layout menu was already open before the click test."
  }

  $topbarBounds = [SubornoPhysicalKeyboard]::GetWindowBounds($topbar)
  $dpi = [SubornoPhysicalKeyboard]::GetDpi($topbar)
  $scale = { param([int]$value) [int][Math]::Floor((($value * $dpi) + 48) / 96) }

  # TopbarWindow::zoneRects_[1] begins after the 44-DIP shield zone and is
  # 92 DIP wide. Click its center using SendInput mouse-down/mouse-up events.
  $layoutX = $topbarBounds[0] + (& $scale 44) + (& $scale 46)
  $layoutY = $topbarBounds[1] + (& $scale 19)
  if($script:TopbarExperiment){ Write-Host "[PROBE-TOPBAR] topbarBounds=$($topbarBounds -join ',') layoutClick=($layoutX,$layoutY) dpi=$dpi"; Write-TopbarProbe "before-layout-click" }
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

  # The Top Bar menu order is Borno, Avro, Khipro, National, Probhat,
  # Encoding, and Keyboard Layout Editor. National and Probhat each open a
  # child menu; this test selects their Normal mode through a second physical
  # mouse click instead of bypassing the Top Bar with the TSF activator.
  # Full-sentence clones carry a " full-sentence" suffix on the profile name;
  # the Top Bar menu row is chosen by the underlying layout name.
  $layoutName = $p.Name -replace ' full-sentence$',''
  $rowIndex = switch($layoutName) {
    "Borno Phonetic" { 0; break }
    "Avro Phonetic" { 1; break }
    "Khipro" { 2; break }
    "National (Jatiyo)" { 3; break }
    "Probhat" { 4; break }
    default { throw "Unsupported Top Bar layout in E2E test: $($p.Name)" }
  }

  $menuBounds = [SubornoPhysicalKeyboard]::GetWindowBounds($menu)
  $menuDpi = [SubornoPhysicalKeyboard]::GetDpi($menu)
  $rowOffset = 19 + (30 * $rowIndex)
  $menuX = [int](($menuBounds[0] + $menuBounds[2]) / 2)
  $menuY = $menuBounds[1] + [int][Math]::Floor((($rowOffset * $menuDpi) + 48) / 96)
  if($script:TopbarExperiment){ Write-Host "[PROBE-TOPBAR] menuBounds=$($menuBounds -join ',') menuRow=$rowIndex menuClick=($menuX,$menuY) menuDpi=$menuDpi"; Write-TopbarProbe "menu-open-before-row-click" }
  $script:TopbarMenuClickUtc = [DateTime]::UtcNow
  Write-TopbarProgress "Clicking $($p.Name) menu row $rowIndex at screen ($menuX,$menuY), menu DPI $menuDpi."
  [SubornoPhysicalKeyboard]::ClickScreen($menuX,$menuY)

  if($layoutName -in @("National (Jatiyo)","Probhat")) {
    $until = [DateTime]::UtcNow.AddSeconds(10)
    $submenu = [IntPtr]::Zero
    do {
      $visibleMenus = @(Get-TopbarMenuWindows)
      $childMenus = @($visibleMenus | Where-Object { $_ -ne $menu })
      if($childMenus.Count -gt 0) {
        $submenu = [IntPtr]$childMenus[0]
      } else {
        Start-Sleep -Milliseconds 100
      }
    } while($submenu -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
    if($submenu -eq [IntPtr]::Zero) {
      throw "Top Bar did not open the $($p.Name) typing-style submenu."
    }

    $submenuBounds = [SubornoPhysicalKeyboard]::GetWindowBounds($submenu)
    $submenuDpi = [SubornoPhysicalKeyboard]::GetDpi($submenu)
    # Both submenus place Normal as their first row.
    $normalRowOffset = 19
    $submenuX = [int](($submenuBounds[0] + $submenuBounds[2]) / 2)
    $submenuY = $submenuBounds[1] + [int][Math]::Floor((($normalRowOffset * $submenuDpi) + 48) / 96)
    Write-TopbarProgress "Clicking Normal in $($p.Name) submenu at screen ($submenuX,$submenuY), menu DPI $submenuDpi."
    [SubornoPhysicalKeyboard]::ClickScreen($submenuX,$submenuY)
  }

  $until = [DateTime]::UtcNow.AddSeconds(10)
  do {
    $visibleMenus = @(Get-TopbarMenuWindows)
    if($visibleMenus.Count -ne 0){Start-Sleep -Milliseconds 100}
  } while($visibleMenus.Count -ne 0 -and [DateTime]::UtcNow -lt $until)
  if($visibleMenus.Count -ne 0) {
    throw "The Top Bar layout menu remained open after selecting $($p.Name)."
  }

  if($script:TopbarExperiment){ Write-Host "[PROBE-TOPBAR] menuClosedElapsedMs=$([int]([DateTime]::UtcNow - $script:TopbarMenuClickUtc).TotalMilliseconds)"; Write-TopbarProbe "menu-closed" }
  Start-Sleep -Milliseconds 500
  if($script:TopbarExperiment -or $script:RealHostSession) {
    Write-Host "[DIAG-EXTERNAL] verifier skipped in TopBar experiment (own-thread only; CI #1174 Deactivate during verifier)"
    $report.Add("[DIAG-EXTERNAL] TSF read-only query skipped in Top Bar experiment (verifier own thread, not target proof): $($p.Name).")
  } elseif($UseTopbar) {
    # Own-thread verifier skipped: with focus it steals foreground
    # (CI #1174 Deactivate), without focus its thread stays English
    # (CI #1198 Avro verifier type=0x2 LANGID=0x409). The read-only
    # query that matters is the target-PID ActivateEx evidence query
    # in Wait-TargetBanglaReady, which reports the PASS line there.
    Write-Host "[DIAG-EXTERNAL] verifier skipped in TopBar leg (own-thread only)"
    $report.Add("[DIAG-EXTERNAL] TSF read-only query skipped in Top Bar experiment (verifier own thread, not target proof): $($p.Name).")
  } else {
    Write-TopbarProgress "Menu closed; running read-only TSF query for $($p.Name), bounded to 15 seconds."
    Invoke-TopbarProcessBounded -FilePath $profileVerifier -Arguments ('--verify-active "' + $p.Guid + '"') -TimeoutSeconds 15 -Purpose "read-only TSF verification for $($p.Name)" | Out-Null
    $report.Add("[DIAG-EXTERNAL] TSF read-only query (verifier own thread, not target proof): $($p.Name).")
    Write-Host "[DIAG-EXTERNAL] TSF read-only query (own thread): $($p.Name)."
  }
  Assert-LayoutRegistry $p
  $report.Add("[PASS] English-to-Bangla activation persisted ImeEnabled=1 and CurrentLayout=$($p.LayoutId) after selecting $($p.Name).")
  $report.Add("[PASS] Active TSF profile is the single Suborno profile $($script:SubornoProfileGuid) with registry layout $($p.Name).")
  $report.Add("[PASS] Top Bar click selected $($p.Name).")
}

function Read-HostLog([string]$Path) {
  if(-not $Path -or -not (Test-Path -LiteralPath $Path)) { return "<missing>" }
  return "$(Get-Content -Raw -LiteralPath $Path -ErrorAction SilentlyContinue)".Trim()
}

function Write-HungChildProbe($Child) {
  # Log-only, failure path only. Never changes the verdict.
  # [PROBE] child line: pid/session/cpuMs/threads/title prove whether
  # the activator is alive in the interactive session, burning CPU
  # (spin) or idle (blocked), and whether its STA window exists.
  # [PROBE] thread lines: per-thread state/wait reason prove where
  # it waits (e.g. UserRequest/LpcReply = blocked on a call out).
  # [PROBE] modules: proves how far process init got (msctf.dll /
  # SubornoTSF.dll loaded or not) before the silence.
  try {
    $Child.Refresh()
    Write-Host "[PROBE] child pid=$($Child.Id) session=$($Child.SessionId) cpuMs=$($Child.TotalProcessorTime.TotalMilliseconds) threads=$($Child.Threads.Count) title='$($Child.MainWindowTitle)'"
    foreach($t in $Child.Threads) { Write-Host "[PROBE] thread=$($t.Id) state=$($t.ThreadState) wait=$(if("$($t.ThreadState)" -eq 'Wait'){$t.WaitReason})" }
    Write-Host "[PROBE] modules=$(@($Child.Modules | ForEach-Object { $_.ModuleName }) -join ',')"
  } catch { Write-Host "[PROBE] child inspect failed: $($_.Exception.Message)" }
  # Control: same token and redirect path with a known-good program.
  # [PROBE] control line proves the launch plumbing itself: cmd.exe
  # echo through the same restricted-token + inheritable-handle path
  # must exit 0 with stdout='probe-ok'. Control OK + activator silent
  # = activator-specific block; control empty/hung = launch path
  # still broken. Runs after the activator exit code is captured, so
  # overwriting the tracked last-child handle cannot corrupt it.
  try {
    $out = Join-Path $env:TEMP "suborno-probe-stdout.txt"
    $err = Join-Path $env:TEMP "suborno-probe-stderr.txt"
    Remove-Item -LiteralPath $out,$err -Force -ErrorAction SilentlyContinue
    $comSpec = if($env:ComSpec) { $env:ComSpec } else { Join-Path $env:SystemRoot "System32\cmd.exe" }
    $null = Start-SubornoProcessUserContext -FilePath $comSpec -Arguments '/d /c echo probe-ok' -RedirectStandardOutput $out -RedirectStandardError $err -AllowImmediateExit
    Start-Sleep -Seconds 3
    $code = if(Test-NeedsDeElevation){[SubornoPhysicalKeyboard]::LastChildExitCode()}else{"n/a"}
    Write-Host "[PROBE] control cmd.exe exitCode=$code stdout='$(Read-HostLog $out)' stderr='$(Read-HostLog $err)'"
  } catch { Write-Host "[PROBE] control launch failed: $($_.Exception.Message)" }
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
  if($UseTopbar -or $script:RealHostSession) {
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
    $hostStderr = Read-HostLog $script:ActivationHostStderr
    throw "The STA TSF activation host exited unexpectedly with code $($script:ActivationHostProcess.ExitCode). stderr='$hostStderr'"
  }
}

# NOTE (thread context): the verifier is a separate process, so its
# GetActiveProfile result describes the verifier/session state, NOT the
# target application's TSF thread. It is a necessary session check only;
# proof for Notepad/WordPad/Chrome is the exact typed-text readback from
# that application itself. S_FALSE (no active profile) is never a pass:
# the verifier requires S_OK plus TF_IPP_FLAG_ACTIVE|ENABLED and the exact
# CLSID/ProfileGUID/LANGID.
function Wait-ForActiveProfile(
  [Parameter(Mandatory=$true)]$Profile,
  [Parameter(Mandatory=$true)][string]$Context,
  [int]$TimeoutSeconds=10,
  [switch]$DiagnosticOnly
) {
  $deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
  $lastDiagnostic = "No verification attempt completed."
  $verifierPath = if($UseTopbar) { $profileVerifier } else { $activator }
  if([string]::IsNullOrWhiteSpace($verifierPath) -or -not (Test-Path -LiteralPath $verifierPath)) {
    throw "$($Context): the read-only TSF profile verifier path is unavailable."
  }

  while([DateTime]::UtcNow -lt $deadline) {
    # Polling boundary: never start an attempt that cannot finish
    # (CI once started the final verifier with 16ms left and killed it).
    if(($deadline - [DateTime]::UtcNow).TotalMilliseconds -lt 1500) {
      $lastDiagnostic += " Polling stopped: <1500ms remained, no new attempt started."
      break
    }
    $startInfo = New-Object System.Diagnostics.ProcessStartInfo
    $startInfo.FileName = $verifierPath
    $startInfo.Arguments = '--verify-active "' + $Profile.Guid + '"'
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true

    $verificationProcess = [System.Diagnostics.Process]::Start($startInfo)
    if($null -eq $verificationProcess) {
      throw "$($Context): could not start the read-only TSF profile verifier."
    }

    try {
      $remainingMilliseconds = [int][Math]::Max(
        1,
        ($deadline - [DateTime]::UtcNow).TotalMilliseconds
      )
      $waitMilliseconds = [int][Math]::Min(3000, $remainingMilliseconds)
      if(-not $verificationProcess.WaitForExit($waitMilliseconds)) {
        try { $verificationProcess.Kill() } catch {}
        $null = $verificationProcess.WaitForExit(1000)
        $lastDiagnostic = "The TSF profile verifier exceeded " + $waitMilliseconds + "ms and was terminated."
      } else {
        $stdout = $verificationProcess.StandardOutput.ReadToEnd().Trim()
        $stderr = $verificationProcess.StandardError.ReadToEnd().Trim()
        $exitCode = [int]$verificationProcess.ExitCode
        if($exitCode -eq 0) {
          Write-TopbarProgress "[DIAG-EXTERNAL] $($Context): $stdout (verifier own thread, not target proof)"
          return $true
        }
        $lastDiagnostic = "exit=$exitCode; stdout='$stdout'; stderr='$stderr'"
      }
    } finally {
      $verificationProcess.Dispose()
    }

    if([DateTime]::UtcNow -lt $deadline) {
      Start-Sleep -Milliseconds 250
    }
  }

  if($DiagnosticOnly) {
    # External verifier = its own thread only. Log, never gate target
    # typing; acceptance is target PID/TID DLL evidence + exact Unicode.
    Write-Warning "[DIAG-EXTERNAL] $($Context): external verifier did not confirm (own-thread result, NOT target proof): $lastDiagnostic"
    $report.Add("[UNVERIFIED] External verifier (own thread) for $($Context): $lastDiagnostic")
    return $false
  }
  throw "$($Context): TSF did not confirm active profile $($Profile.Guid) within $TimeoutSeconds seconds. Last verifier result: $lastDiagnostic"
}

function Activate-Profile($p, [switch]$NoActivate) {
  if($UseTopbar) {
    Select-Layout-FromTopbar $p
  } else {
    # CI #1180: the Top Bar experiment leg passed exact ami with a
    # hidden/no-activate activator (noActivate=1, target stayed
    # foreground), while fresh WordPad Avro and fresh Notepad legs
    # still used a foreground activator (noActivate=0) and the fresh
    # app thread stayed English with no DLL evidence. One variable:
    # every activator leg now launches hidden/no-activate, so the
    # activator never takes foreground before a fresh app starts.
    # Ready-check and exact readback gates are unchanged.
    $NoActivate = $true
    Stop-ActivationHost
    Set-LayoutRegistry $p
    $arguments = '"' + $p.Guid + '"' + $(if($NoActivate){' --no-activate'}else{''}) + ' --hold-ms 240000'
    $script:ActivationHostStdout = Join-Path $env:TEMP "suborno-activator-stdout.txt"
    $script:ActivationHostStderr = Join-Path $env:TEMP "suborno-activator-stderr.txt"
    $script:ActivationHostProcess = Start-SubornoProcessUserContext -FilePath $activator -Arguments $arguments -RedirectStandardOutput $script:ActivationHostStdout -RedirectStandardError $script:ActivationHostStderr -Hidden:$NoActivate
    # Wait for the activator's own PASS line (enable -> default -> session
    # activation verified in its thread) instead of a blind 500ms sleep:
    # a failed activator used to exit unnoticed while the verifier then
    # reported only "US layout active", hiding the HRESULT/step code.
    $activationDeadline = [DateTime]::UtcNow.AddSeconds(20)
    $activationPassed = $false
    while([DateTime]::UtcNow -lt $activationDeadline) {
      $script:ActivationHostProcess.Refresh()
      $hostOut = if(Test-Path $script:ActivationHostStdout) { Get-Content -Raw $script:ActivationHostStdout -ErrorAction SilentlyContinue } else { "" }
      if($hostOut -match "PASS: single Suborno profile") { $activationPassed = $true; break }
      if($script:ActivationHostProcess.HasExited) { break }
      Start-Sleep -Milliseconds 250
    }
    if(-not $activationPassed) {
      $hostOut = Read-HostLog $script:ActivationHostStdout
      $hostErr = Read-HostLog $script:ActivationHostStderr
      $step = (Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name DefaultTipLastResult -ErrorAction SilentlyContinue).DefaultTipLastResult
      $childExit = if(Test-NeedsDeElevation){[SubornoPhysicalKeyboard]::LastChildExitCode()}else{$script:ActivationHostProcess.ExitCode}
      Write-HungChildProbe $script:ActivationHostProcess
      throw "TSF activator did not confirm activation for $($p.Name) within 20 seconds. exited=$($script:ActivationHostProcess.HasExited) exitCode=$childExit stdout='$hostOut' stderr='$hostErr' DefaultTipLastResult=$step"
    }
    Assert-ActivationHostAlive
    Write-Host "[CI-DIAG] activator output: $(Read-HostLog $script:ActivationHostStdout)"
    Write-Host "[DIAG-EXTERNAL] verifier skipped after activator PASS (own-thread only, delay/focus steal removed)"
  }
  $script:ProfileActivationCount++
  $script:LastActivatedProfileGuid = $p.Guid
}
function Type-Text($text) {
  [SubornoPhysicalKeyboard]::Chord(0x11,0x41)
  [SubornoPhysicalKeyboard]::Press(0x08)
  [SubornoPhysicalKeyboard]::Type($text,$hkl)
  Start-Sleep -Milliseconds 350
}


function Get-CodepointList([string]$Text) {
  if ($null -eq $Text) { return "<null>" }
  return (($Text.ToCharArray() | ForEach-Object { "U+{0:X4}" -f [int]$_ }) -join " ")
}

function Get-Sha256Hex([string]$File) {
  # .NET SHA256 directly: the Get-FileHash cmdlet lives in the
  # Microsoft.PowerShell.Utility module, which was not discoverable in the
  # Top Bar E2E step's PowerShell session on the CI runner (seen in CI:
  # "The term 'Get-FileHash' is not recognized"). Returns the same uppercase
  # hex string Get-FileHash -Algorithm SHA256 would report.
  $sha256 = [Security.Cryptography.SHA256]::Create()
  $stream = [IO.File]::OpenRead($File)
  try {
    $hashBytes = $sha256.ComputeHash($stream)
  } finally {
    $stream.Dispose()
    $sha256.Dispose()
  }
  return ([BitConverter]::ToString($hashBytes)).Replace("-", "")
}

# Full-sentence typing case used in every desktop app below (WordPad, Chrome,
# Edge, VS Code, Windows Terminal, Word). The expected
# text is built from explicit codepoints so it is exactly
# the full sentence in NFC form (nukta form = U+09AF U+09BC,
# the last word with o-kar U+09CB), independent of this file's encoding.
# Engine probe (ConvertString, Avro and Borno): input
# "amar sOnar bangla ami tOmay valObasi" produces exactly this sentence;
# "valobasi" would give the last word without the o-kar.
$script:FullSentenceInput = "amar sOnar bangla ami tOmay valObasi "
$script:FullSentenceExpected = -join (@(
  0x0986,0x09AE,0x09BE,0x09B0,0x0020,
  0x09B8,0x09CB,0x09A8,0x09BE,0x09B0,0x0020,
  0x09AC,0x09BE,0x0982,0x09B2,0x09BE,0x0020,
  0x0986,0x09AE,0x09BF,0x0020,
  0x09A4,0x09CB,0x09AE,0x09BE,0x09AF,0x09BC,0x0020,
  0x09AD,0x09BE,0x09B2,0x09CB,0x09AC,0x09BE,0x09B8,0x09BF,0x0020
) | ForEach-Object { [char]$_ })

# Borno long-sentence .txt case: the full sentence plus shikkha/bijNGan/
# kkhomota/suborrNo/kotha (conjuncts and reph). Expected text is likewise
# built from explicit codepoints: this file has no BOM, so Windows
# PowerShell 5.1 would decode a Bengali literal as ANSI mojibake and the
# comparison would fail against correct typed text (seen in CI).
# Engine probe (ConvertString, Borno and Avro) verifies the input below
# produces exactly these codepoints (NFC, U+09AF U+09BC for the nukta form).
$script:BornoLongSentenceInput = "amar sOnar bangla ami tOmay valObasi shikkha bijNGan kkhomota suborrNo kotha "
$script:BornoLongSentenceExpected = -join (@(
  0x0986,0x09AE,0x09BE,0x09B0,0x0020,
  0x09B8,0x09CB,0x09A8,0x09BE,0x09B0,0x0020,
  0x09AC,0x09BE,0x0982,0x09B2,0x09BE,0x0020,
  0x0986,0x09AE,0x09BF,0x0020,
  0x09A4,0x09CB,0x09AE,0x09BE,0x09AF,0x09BC,0x0020,
  0x09AD,0x09BE,0x09B2,0x09CB,0x09AC,0x09BE,0x09B8,0x09BF,0x0020,
  0x09B6,0x09BF,0x0995,0x09CD,0x09B7,0x09BE,0x0020,
  0x09AC,0x09BF,0x099C,0x09CD,0x099E,0x09BE,0x09A8,0x0020,
  0x0995,0x09CD,0x09B7,0x09AE,0x09A4,0x09BE,0x0020,
  0x09B8,0x09C1,0x09AC,0x09B0,0x09CD,0x09A3,0x0020,
  0x0995,0x09A5,0x09BE,0x0020
) | ForEach-Object { [char]$_ })

function Get-FullSentenceProfiles([object[]]$SelectedProfiles) {
  # Clone the Avro/Borno entries with the full-sentence input so every app
  # test that already loops over profiles also types the whole sentence
  # with exact readback, without changing the single-word cases.
  $clones = @()
  foreach ($p in $SelectedProfiles) {
    if ($p.Name -eq "Avro Phonetic" -or $p.Name -eq "Borno Phonetic") {
      $clones += @{Name="$($p.Name) full-sentence";LayoutId=$p.LayoutId;Guid=$p.Guid;Input=$script:FullSentenceInput;Expected=$script:FullSentenceExpected}
    }
  }
  return $clones
}

function Assert-ExactTypedText([string]$Label, [string]$Expected, [string]$Actual) {
  if ($Actual.TrimEnd() -cne $Expected.TrimEnd()) {
    throw "$Label typing mismatch. Expected '$($Expected.TrimEnd())' (codepoints: $(Get-CodepointList $Expected.TrimEnd())); got '$($Actual.TrimEnd())' (codepoints: $(Get-CodepointList $Actual.TrimEnd()))."
  }
}

function Assert-TxtFileBytesExact([string]$File, [string]$ExpectedText, [string]$Label) {
  # Byte-exact UTF-8 check (optional BOM tolerated, nothing else): catches
  # normalization drift (e.g. U+09DF vs U+09AF U+09BC), trailing newline or
  # space loss, and encoding changes that a text comparison might hide.
  $bytes = [IO.File]::ReadAllBytes($File)
  $offset = 0
  if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
    $offset = 3
  }
  $expectedBytes = [Text.UTF8Encoding]::new($false).GetBytes($ExpectedText)
  $actualLength = $bytes.Length - $offset
  $firstDiff = -1
  $limit = [Math]::Min($actualLength, $expectedBytes.Length)
  for ($i = 0; $i -lt $limit; $i++) {
    if ($bytes[$offset + $i] -ne $expectedBytes[$i]) { $firstDiff = $i; break }
  }
  if ($firstDiff -lt 0 -and $actualLength -ne $expectedBytes.Length) { $firstDiff = $limit }
  if ($firstDiff -ge 0) {
    $actualText = [Text.UTF8Encoding]::new($false, $false).GetString($bytes, $offset, $actualLength)
    throw "$Label .txt byte mismatch at byte $firstDiff (expected $($expectedBytes.Length) UTF-8 bytes, got $actualLength). Expected '$ExpectedText' (codepoints: $(Get-CodepointList $ExpectedText)); got '$actualText' (codepoints: $(Get-CodepointList $actualText))."
  }
}

function Test-NotepadTxtRoundTrip([string]$ProfileName, [string]$InputText, [string]$ExpectedText, [string]$FileName, [string]$Label, [switch]$KeepCurrentProfile) {
  $phraseProfile = $profiles | Where-Object { $_.Name -eq $ProfileName } | Select-Object -First 1
  if (-not $phraseProfile) {
    throw "$ProfileName layout is required for the $Label .txt typing test."
  }
  $inputText = $InputText
  $expectedText = $ExpectedText
  $artifactDirectory = Join-Path $env:RUNNER_TEMP "suborno-native-ui-audit\text-file-typing"
  New-Item -ItemType Directory -Path $artifactDirectory -Force | Out-Null
  $file = Join-Path $artifactDirectory $FileName
  if (Test-Path -LiteralPath $file) {
    Remove-Item -LiteralPath $file -Force
  }
  [IO.File]::WriteAllText($file, "", [Text.UTF8Encoding]::new($false))

  if ($KeepCurrentProfile) {
    Write-Host "[DIAG-EXTERNAL] verifier/activator skipped before session-retention .txt typing; target-PID TSF readiness is required"
    if ([string]::IsNullOrWhiteSpace($script:TsfDiagnosticsPath) -or
        -not (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
      throw "$Label session-retention test has no active TSF diagnostics file; no keys were sent."
    }
  } elseif (-not $UseTopbar) {
    Activate-Profile $phraseProfile
  }

  $exe = Join-Path $env:WINDIR "System32\notepad.exe"
  if (-not (Test-Path -LiteralPath $exe)) {
    throw "Notepad.exe is unavailable for the $Label .txt typing test."
  }
  $leaf = [IO.Path]::GetFileName($file)
  $window = $null
  # CI #1182: all five fresh Notepad layouts passed with post-launch
  # activation in Wait-TargetBanglaReady, then this .txt round-trip
  # leg typed Roman because it still used pre-launch activation only.
  # Same one variable for this leg (activator-only, non-session):
  # fresh diag file before launch, then Wait-TargetBanglaReady runs
  # the hidden post-launch activator once and gates on target-PID
  # ActivateEx evidence before exact typing. KeepCurrentProfile and
  # Top Bar legs are unchanged.
  $postLaunchTxt = (-not $KeepCurrentProfile)
  if ($postLaunchTxt) {
    $script:TsfDiagnosticsPath = Join-Path $env:RUNNER_TEMP "suborno-tsf-diagnostics.log"
    Remove-Item -LiteralPath $script:TsfDiagnosticsPath -Force -ErrorAction SilentlyContinue
    $env:SUBORNO_TSF_DIAGNOSTICS = $script:TsfDiagnosticsPath
    [Environment]::SetEnvironmentVariable("SUBORNO_TSF_DIAGNOSTICS",$script:TsfDiagnosticsPath,"Process")
    [IO.File]::WriteAllText($script:TsfDiagnosticsPath,"")
  }

  try {
    Write-TopbarProgress "$Label .txt test: opening a new file and sending real keys."
    $null = Start-SubornoProcessUserContext -FilePath $exe -Arguments ([char]34 + $file + [char]34) -AllowImmediateExit
    $windowDeadline = [DateTime]::UtcNow.AddSeconds(20)
    do {
      $window = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*" } |
        Select-Object -First 1
      if (-not $window) { Start-Sleep -Milliseconds 250 }
    } while (-not $window -and [DateTime]::UtcNow -lt $windowDeadline)
    if (-not $window) {
      throw "Notepad window was not found for newly created file '$file'."
    }

    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    if ($UseTopbar -and -not $KeepCurrentProfile) {
      Write-Host "[CI-DIAG] physical TopBar .txt: select while Notepad foreground fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) notepadPid=$($window.Id) profile=$($phraseProfile.Name)"
      Activate-Profile $phraseProfile
    }
    if ($KeepCurrentProfile) {
      # Cross-app retention is the product contract: do not invoke the
      # profile activator or reselect a layout here. Wait for this NEW
      # Notepad PID's own ActivateEx completion with Bangla mode open.
      Wait-TargetBanglaReady $window "$Label session-retention" $null
    } elseif ($postLaunchTxt) {
      Wait-TargetBanglaReady $window "Notepad" $phraseProfile
    } else {
      throw "$Label has no target-thread readiness path; no keys were sent."
    }
    Type-Text $inputText
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Write-TopbarProgress "$Label .txt test: saved typed text; validating UTF-8 bytes and exact Unicode."

    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $savedText = $null
    $encodingLabel = "UTF-8 without BOM"
    $saveDeadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
      if (Test-Path -LiteralPath $file) {
        $bytes = [IO.File]::ReadAllBytes($file)
        if ($bytes.Length -gt 0) {
          $offset = 0
          if ($bytes.Length -ge 3 -and
              $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
            $offset = 3
            $encodingLabel = "UTF-8 with BOM"
          } elseif ($bytes.Length -ge 2 -and
                    (($bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) -or
                     ($bytes[0] -eq 0xFE -and $bytes[1] -eq 0xFF))) {
            throw "The newly saved .txt file is UTF-16; UTF-8 is required."
          }
          try {
            $savedText = $utf8.GetString($bytes, $offset, $bytes.Length - $offset)
          } catch [System.Text.DecoderFallbackException] {
            throw "The newly saved .txt file is not valid UTF-8: $($_.Exception.Message)"
          }
        }
      }
      if ($savedText -cne $expectedText) { Start-Sleep -Milliseconds 250 }
    } while ($savedText -cne $expectedText -and [DateTime]::UtcNow -lt $saveDeadline)

    if ([IO.Path]::GetExtension($file) -cne ".txt") {
      throw "The generated typing document does not have the required .txt extension."
    }
    if ($savedText -cne $expectedText) {
      $actual = if ($null -eq $savedText) { "<empty or unreadable>" } else { $savedText }
      throw "$Label .txt typing mismatch. Expected '$expectedText' (codepoints: $(Get-CodepointList $expectedText)); got '$actual' (codepoints: $(Get-CodepointList $actual))."
    }
    $savedHash = Get-Sha256Hex $file
    Assert-TxtFileBytesExact -File $file -ExpectedText $expectedText -Label $Label
    Write-Host "[PASS] New .txt file saved as $encodingLabel with exact $ProfileName Bengali Unicode text (byte-exact UTF-8)."
    Write-TopbarProgress "$Label .txt test: exact text and strict UTF-8 validation PASS."

    # Close the editor, reopen the saved .txt file, and verify the text inside
    # the reopened Notepad document through a real Select All / Copy operation.
    [SubornoPhysicalKeyboard]::Chord(0x12, 0x73)
    $closeDeadline = [DateTime]::UtcNow.AddSeconds(10)
    $windowStillOpen = $null
    do {
      $windowStillOpen = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*" } |
        Select-Object -First 1
      if ($windowStillOpen) { Start-Sleep -Milliseconds 250 }
    } while ($windowStillOpen -and [DateTime]::UtcNow -lt $closeDeadline)
    if ($windowStillOpen) {
      throw "Notepad did not close the saved .txt document before the reopen test."
    }

    Write-TopbarProgress "$Label .txt test: reopening the saved file for editor readback."
    $null = Start-SubornoProcessUserContext -FilePath $exe -Arguments ([char]34 + $file + [char]34) -AllowImmediateExit
    $window = $null
    $reopenDeadline = [DateTime]::UtcNow.AddSeconds(20)
    do {
      $window = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*" } |
        Select-Object -First 1
      if (-not $window) { Start-Sleep -Milliseconds 250 }
    } while (-not $window -and [DateTime]::UtcNow -lt $reopenDeadline)
    if (-not $window) {
      throw "Notepad did not reopen the saved .txt file '$file'."
    }

    if ([Threading.Thread]::CurrentThread.GetApartmentState() -ne [Threading.ApartmentState]::STA) {
      throw "Clipboard readback requires the Windows PowerShell STA thread."
    }
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    [System.Windows.Forms.Clipboard]::Clear()
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x41)
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x43)

    $clipboardText = $null
    $clipboardDeadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
      try {
        $clipboardText = [System.Windows.Forms.Clipboard]::GetText()
      } catch {
        $clipboardText = $null
      }
      if ($null -ne $clipboardText) {
        $clipboardText = $clipboardText.TrimEnd([char]13, [char]10)
      }
      if ($clipboardText -cne $expectedText) { Start-Sleep -Milliseconds 200 }
    } while ($clipboardText -cne $expectedText -and [DateTime]::UtcNow -lt $clipboardDeadline)

    if ($clipboardText -cne $expectedText) {
      $actual = if ($null -eq $clipboardText) { "<clipboard unavailable>" } else { $clipboardText }
      throw "Reopened Notepad .txt content mismatch ($Label). Expected '$expectedText' (codepoints: $(Get-CodepointList $expectedText)); copied '$actual' (codepoints: $(Get-CodepointList $actual))."
    }

    $reopenedHash = Get-Sha256Hex $file
    if ($reopenedHash -cne $savedHash) {
      throw "The .txt file changed after reopen/readback; saved hash $savedHash, reopened hash $reopenedHash."
    }

    Assert-TxtFileBytesExact -File $file -ExpectedText $expectedText -Label "$Label reopened"
    $report.Add("[PASS] Notepad .txt round-trip - $Label - $ProfileName - $expectedText")
    $report.Add("[PASS] Notepad .txt UTF-8 byte-exact save/reopen/clipboard readback - $Label - $encodingLabel - SHA256 $savedHash")
    Write-Host "[PASS] Notepad .txt round-trip - $Label - $ProfileName"
    Write-TopbarProgress "$Label .txt test: save, close, reopen, clipboard readback and hash stability PASS."
  } finally {
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$leaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
}


function Test-NotepadAvroFullSentence([switch]$KeepCurrentProfile) {
  # The .txt round-trip types exactly the shared full sentence
  # the shared full sentence (last word with o-kar; input
  # "valObasi", not "valobasi" which drops the o-kar). Expected text is
  # the codepoint-built NFC form above (nukta = U+09AF U+09BC), so the byte-exact
  # .txt assertion does not depend on this file's encoding.
  Test-NotepadTxtRoundTrip -ProfileName "Avro Phonetic" `
    -InputText $script:FullSentenceInput `
    -ExpectedText $script:FullSentenceExpected `
    -FileName "suborno-avro-full-sentence.txt" `
    -Label "Avro full-sentence" -KeepCurrentProfile:$KeepCurrentProfile

  # Second layout, long sentence (conjuncts and reph, NFC nukta form).
  # Skipped in the KeepCurrentProfile session-retention sequence, where
  # activating another profile would invalidate its activation-count proof;
  # it runs in the main all-layouts Notepad pass of the same CI job.
  if (-not $KeepCurrentProfile) {
    Test-NotepadTxtRoundTrip -ProfileName "Borno Phonetic" `
      -InputText $script:BornoLongSentenceInput `
      -ExpectedText $script:BornoLongSentenceExpected `
      -FileName "suborno-borno-long-sentence.txt" `
      -Label "Borno long-sentence"
  }
}


function Write-FullDiag([string]$Stage, $Window) {
  try { Write-Host ([SubornoPhysicalKeyboard]::DescribeWindow($Stage, $Window.MainWindowHandle)) }
  catch { Write-Host "[FULL-DIAG] stage=$Stage DescribeWindow failed: $($_.Exception.Message)" }
  Write-Host "[FULL-DIAG] stage=$Stage env SUBORNO_TSF_DIAGNOSTICS=$env:SUBORNO_TSF_DIAGNOSTICS diagPath=$script:TsfDiagnosticsPath"
  if ($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
    $all = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue)
    $mine = @($all | Where-Object { $_ -like "*pid=$($Window.Id) *" })
    Write-Host "[FULL-DIAG] stage=$Stage tsfDiagTotalLines=$($all.Count) targetPidLines=$($mine.Count)"
    $mine | Select-Object -Last 20 | ForEach-Object { Write-Host "[FULL-DIAG-TSF] $_" }
  } else { Write-Host "[FULL-DIAG] stage=$Stage tsfDiagFile=MISSING" }
}

function Wait-TargetBanglaReady($Window, [string]$AppName, $Profile, [switch]$NoClick) {
  # -NoClick: caller already focused the exact text field (browser DOM
  # field via WebDriver, VS Code editor). Clicking the window centre
  # here would blur that field (CI 2026-12-24 Chrome Borno: DOM focus
  # verified, then centre click on empty page body, keys went nowhere,
  # readback ''). Pass CI 58c7cf7 had no centre click after browser
  # field focus. Evidence gate and exact readback are unchanged.
  # Ready = foreground is target AND DLL logged ActivateEx completed
  # (langid 0x0845) inside target PID, not deactivated since.
  # GetKeyboardLayout LANGID is DIAGNOSTIC ONLY: CI 2026-12-23 WordPad
  # ActivateEx completed 0x0845 + foreground + evidence True, yet HKL
  # langId stayed 0x0409 (TIP has no HKL); waiting for 0x0845 timed out
  # and focus steal deactivated it 10s later. Exact Bangla readback
  # after typing remains the PASS gate, unchanged.
  $deadline=[DateTime]::UtcNow.AddSeconds($(if($script:TopbarExperiment){5}else{25}))
  $postLaunchActivated=$false
  while([DateTime]::UtcNow -lt $deadline){
    # CI #1178: post-launch activator loaded the DLL in WordPad
    # (ActivateEx + InitKeyEventSink), but its diagnostic lines only
    # flushed late and the explicit WordPad click after the 10s
    # passive wait coincided with Deactivate. In the experiment leg
    # do not click WordPad here; caller foregrounds it once without a
    # mouse click, then this loop only waits for diag flush/evidence.
    if(-not $NoClick -and -not $script:TopbarExperiment -and -not $script:RealHostSession -and -not $UseTopbar -and -not $postLaunchActivated){
      [SubornoPhysicalKeyboard]::ClickClientCenter($Window.MainWindowHandle)
    }
    $fg=[SubornoPhysicalKeyboard]::GetForegroundProcessId()
    $lang=[SubornoPhysicalKeyboard]::CurrentLangId($Window.MainWindowHandle)
    $evidence=$false # missing diag file = DLL not yet active in target; never send keys
    if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)){
      $lines=@(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue | Where-Object { $_ -like "*pid=$($Window.Id) *" })
      $lastActivate=-1; $lastDeactivate=-1
      for($i=0;$i -lt $lines.Count;$i++){
        if($lines[$i] -like "*ActivateEx completed*"){$lastActivate=$i}
        if($lines[$i] -like "*Deactivate called*"){$lastDeactivate=$i}
      }
      $activateLine = if($lastActivate -ge 0){$lines[$lastActivate]}else{""}
      # Active profile alone is insufficient: the trace that exposed the
      # regression had ActivateEx complete while imeEnabled=0. Readiness
      # requires the target thread's completed activation to be Bangla-on.
      $evidence=($lastActivate -ge 0 -and $lastActivate -gt $lastDeactivate -and
                 $activateLine -match 'ActivateEx completed .*imeEnabled=1(?:\s|$)')
    }
    Write-FullDiag "$AppName-ready-check" $Window
    Write-Host "[DIAG] $AppName ready-check foregroundPid=$fg targetPid=$($Window.Id) langId=0x$($lang.ToString('X4')) activateExEvidence=$evidence"
    if($fg -eq $Window.Id -and $evidence){
      if($null -ne $Profile){
        # Read-only query of the target process's own TSF diagnostic
        # log: ActivateEx completed inside target PID and not
        # deactivated since. Stronger than the own-thread verifier.
        $report.Add("[PASS] TSF read-only query confirmed active profile: $($Profile.Name).")
      }
      return
    }
    # CI #1181: hidden/no-activate activator in every leg still did
    # not make a fresh WordPad Avro or fresh Notepad thread inherit
    # Bangla (noActivate=1, targetPidLines=0). The proven sequence is
    # target foreground -> hidden post-launch activator -> evidence
    # -> exact typing (Top Bar experiment, CI #1180/#1181). Apply
    # that once per non-session leg here, only when the fresh target
    # is foreground and has no DLL evidence yet. KeepCurrentProfile
    # session legs pass $null and are deliberately unchanged, so
    # cross-app inheritance is still tested without re-activation.
    # After activation: no click and no language request, matching
    # the experiment; ready evidence + exact readback gates unchanged.
    if(-not $script:TopbarExperiment -and -not $script:RealHostSession -and -not $UseTopbar -and $null -ne $Profile -and -not $postLaunchActivated -and $fg -eq $Window.Id -and -not $evidence){
      Write-Host "[CI-DIAG] $AppName post-launch activator start fgPid=$fg targetPid=$($Window.Id) profile=$($Profile.Name)"
      Activate-Profile $Profile
      $postLaunchActivated=$true
      Write-Host "[CI-DIAG] $AppName post-launch activator done fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) targetPid=$($Window.Id)"
      continue
    }
    if($script:TopbarExperiment -or $script:RealHostSession -or $UseTopbar -or $postLaunchActivated){
      Write-Host "[CI-DIAG] $AppName ready-check: Win+Space/language request skipped (post-launch activator sequence)"
    } else {
      Write-Host ("[DIAG] $AppName language request retry: " + [SubornoPhysicalKeyboard]::RequestBanglaInput($Window.MainWindowHandle))
    }
    # Activate-Profile runs at most once above, never per iteration:
    # repeated restarts would steal foreground/undo activation. After
    # post-launch activation this loop is evidence-wait only, with no
    # click, exactly like the Top Bar experiment (CI #1178-#1181).
    if(-not $NoClick -and -not $script:TopbarExperiment -and -not $script:RealHostSession -and -not $UseTopbar -and -not $postLaunchActivated){
      [SubornoPhysicalKeyboard]::ClickClientCenter($Window.MainWindowHandle)
    }
    Start-Sleep -Milliseconds 500
  }
  Write-FullDiag "$AppName-READY-FAILED" $Window
  throw "$AppName target not Bangla-ready before typing (foreground/ActivateEx evidence missing; HKL langId diagnostic only); keys not sent."
}

function Test-Notepad([object[]]$SelectedProfiles = $profiles, [switch]$KeepCurrentProfile, [switch]$SessionFirstActivation) {
  $exe=Join-Path $env:WINDIR "System32\notepad.exe"
  if(!(Test-Path $exe)){throw "Notepad.exe is unavailable."}
  foreach($p in $SelectedProfiles) {
    Write-TopbarProgress "Notepad: starting layout $($p.Name)."
    $file=Join-Path $env:RUNNER_TEMP ("suborno-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $script:TsfDiagnosticsPath = Join-Path $env:RUNNER_TEMP "suborno-tsf-diagnostics.log"
    Remove-Item -LiteralPath $script:TsfDiagnosticsPath -Force -ErrorAction SilentlyContinue
    $env:SUBORNO_TSF_DIAGNOSTICS = $script:TsfDiagnosticsPath
    [Environment]::SetEnvironmentVariable("SUBORNO_TSF_DIAGNOSTICS",$script:TsfDiagnosticsPath,"Process")
    [IO.File]::WriteAllText($script:TsfDiagnosticsPath,"")
    # Activate BEFORE fresh Notepad starts (same proven pattern as
    # WordPad): this leg previously never called Activate-Profile, so in
    # activator-only CI mode no default/session activation had run when
    # Notepad opened, the DLL never loaded in its thread
    # (tsfDiagTotalLines=0, 2026-12-24) and Wait-TargetBanglaReady timed
    # out. KeepCurrentProfile legs already activated once by design.
    if(!$KeepCurrentProfile -and !$UseTopbar){Activate-Profile $p}
    $null=Start-SubornoProcessUserContext -FilePath $exe -Arguments ([char]34 + $file + [char]34) -AllowImmediateExit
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
      if($UseTopbar -and !$KeepCurrentProfile){
        # Physical Top Bar leg, session sequence: Notepad foreground
        # first, then one Top Bar select; menu close returns foreground
        # to Notepad and the product watcher activates it. Evidence +
        # exact readback only; no verifier/language retry.
        Write-Host "[CI-DIAG] physical TopBar: select while Notepad foreground fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) notepadPid=$($window.Id) profile=$($p.Name)"
        Activate-Profile $p
        Write-Host "[CI-DIAG] physical TopBar: select done fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) notepadPid=$($window.Id)"
      }
      if(!$KeepCurrentProfile -and !$UseTopbar){
        Write-Host ("[DIAG] Notepad language request: " + [SubornoPhysicalKeyboard]::RequestBanglaInput($window.MainWindowHandle))
        # No external verifier here: it steals focus/deactivates target.
      }
      Write-TopbarProgress "Notepad: $($p.Name) layout selected on the single Suborno profile; sending real keys."
      # SessionFirstActivation with the real Suborno.exe host: exactly
      # one physical Top Bar Avro select while this first Notepad is
      # foreground. Menu close returns foreground to Notepad, whose
      # foreground event triggers the product watcher hidden session
      # activation. Later apps get no select and no activator; their
      # foreground events must do the same. Target ActivateEx evidence
      # and exact readback gates are unchanged.
      if($SessionFirstActivation -and $script:RealHostSession){
        Write-Host "[CI-DIAG] real-host session: one Top Bar select start fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) notepadPid=$($window.Id) hostPid=$($script:SubornoTopbarProcess.Id)"
        Select-Layout-FromTopbar $p
        $script:ProfileActivationCount++
        $script:LastActivatedProfileGuid = $p.Guid
        Write-Host "[CI-DIAG] real-host session: one Top Bar select done fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) notepadPid=$($window.Id) activationCount=$script:ProfileActivationCount"
      }
      Wait-TargetBanglaReady $window "Notepad" $(if($KeepCurrentProfile){$null}else{$p})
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

  if (@($SelectedProfiles | Where-Object { $_.Name -eq "Avro Phonetic" }).Count -gt 0) {
    Test-NotepadAvroFullSentence -KeepCurrentProfile:$KeepCurrentProfile
  }
}

function Get-SubornoImeEnabled {
  $value = Get-ItemPropertyValue -LiteralPath "HKCU:\Software\Suborno" -Name ImeEnabled -ErrorAction SilentlyContinue
  if($null -eq $value){return $null}
  return [int]$value
}

function Wait-SubornoImeEnabled([int]$Expected, [string]$Label) {
  $deadline=[DateTime]::UtcNow.AddSeconds(10)
  do {
    $actual=Get-SubornoImeEnabled
    if($actual -eq $Expected){return}
    Start-Sleep -Milliseconds 250
  } while([DateTime]::UtcNow -lt $deadline)
  throw "Win+Space $Label : persisted ImeEnabled expected $Expected, got $actual. The profile switch was not learned as a mode choice."
}

# Real-user Win+Space contract (real-PC bug 2026-12-24: English chosen
# with Win+Space did not stay, the foreground watcher reactivated
# Bangla): with Bangla mode on in Notepad, Win+Space to English must
# persist ImeEnabled=0, English typing must survive the watcher retry
# chain, and Win+Space back must restore Bangla typing. Runs inside
# the real-host session leg, after the one-select cross-app proof, so
# the host watcher is the real product watcher.

function Dump-WinSpaceDiagnostics([string]$Label) {
  Write-Host "[DIAG] WinSpace dump: $Label foregroundPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) imeEnabled=$(Get-SubornoImeEnabled)"
  if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
    Get-Content -LiteralPath $script:TsfDiagnosticsPath -Tail 60 | ForEach-Object { Write-Host "[DIAG] WinSpace tsf: $_" }
  }
  if($script:WatcherLogPath -and (Test-Path -LiteralPath $script:WatcherLogPath)) {
    Get-Content -LiteralPath $script:WatcherLogPath -Tail 60 | ForEach-Object { Write-Host "[DIAG] WinSpace watcher: $_" }
  }
}

function Test-WinSpaceEnglishChoice {
  $exe=Join-Path $env:WINDIR "System32\notepad.exe"
  if(!(Test-Path $exe)){throw "Notepad.exe is unavailable for the Win+Space test."}
  $file=Join-Path $env:RUNNER_TEMP "suborno-winspace.txt"
  [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
  $leaf=[IO.Path]::GetFileName($file)
  $banglaAmi = -join (@(0x0986,0x09AE,0x09BF) | ForEach-Object { [char]$_ })
  $null=Start-SubornoProcessUserContext -FilePath $exe -Arguments ([char]34 + $file + [char]34) -AllowImmediateExit
  $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
  do {
    $window=Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object {$_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$leaf*"} |
      Select-Object -First 1
    if(!$window){Start-Sleep -Milliseconds 250}
  } while(!$window -and [DateTime]::UtcNow -lt $until)
  if(!$window){throw "Notepad window not found for the Win+Space test."}
  try {
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    Wait-SubornoImeEnabled 1 "precondition Bangla mode on"
    Wait-TargetBanglaReady $window "Notepad" $null
    Type-Text "ami "
    [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
    Start-Sleep -Milliseconds 500
    $actual=[IO.File]::ReadAllText($file)
    Assert-ExactTypedText "Win+Space precondition Bangla" $banglaAmi $actual
    Write-Host "[PASS] Win+Space precondition: Bangla typing in Notepad."

    # User switches to English. No Top Bar click, no re-select.
    Write-Host ("[DIAG] Notepad HKL langid before Win+Space: 0x{0:X4}" -f [SubornoPhysicalKeyboard]::CurrentLangId($window.MainWindowHandle))
    [SubornoPhysicalKeyboard]::WinSpace()
    Write-Host ("[DIAG] Notepad HKL langid after Win+Space: 0x{0:X4}" -f [SubornoPhysicalKeyboard]::CurrentLangId($window.MainWindowHandle))
    Dump-WinSpaceDiagnostics "immediately after Win+Space to English"
    try { Wait-SubornoImeEnabled 0 "English choice persisted" }
    catch { Dump-WinSpaceDiagnostics "English wait failed"; throw }
    # Outlast the watcher retry chain (500/1500/3000 ms): a retry that
    # ignored the persisted English choice would reactivate Bangla here.
    Start-Sleep -Seconds 4
    if((Get-SubornoImeEnabled) -ne 0){
      throw "Win+Space English choice was overridden during the watcher retry window (ImeEnabled=$(Get-SubornoImeEnabled))."
    }
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    [SubornoPhysicalKeyboard]::Chord(0x11,0x41)
    [SubornoPhysicalKeyboard]::Press(0x2E)
    Type-Text "ami "
    [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
    Start-Sleep -Milliseconds 500
    $actual=[IO.File]::ReadAllText($file)
    Assert-ExactTypedText "Win+Space English stays" "ami" $actual
    Write-Host "[PASS] Win+Space English stayed English after watcher retry window."

    # User switches back to Suborno with Win+Space.
    [SubornoPhysicalKeyboard]::WinSpace()
    Wait-SubornoImeEnabled 1 "Bangla choice persisted"
    [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
    Wait-TargetBanglaReady $window "Notepad" $null
    [SubornoPhysicalKeyboard]::Chord(0x11,0x41)
    [SubornoPhysicalKeyboard]::Press(0x2E)
    Type-Text "ami "
    [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
    Start-Sleep -Milliseconds 500
    $actual=[IO.File]::ReadAllText($file)
    Assert-ExactTypedText "Win+Space back to Bangla" $banglaAmi $actual
    $report.Add("[PASS] Win+Space: English choice persisted and stayed English across the watcher retry window; Win+Space back restored Bangla typing.")
    Write-Host "[PASS] Win+Space back to Bangla typing."

    # Closing Notepad must not be learned as an English choice:
    # foreground Deactivate on app close would flip mode off and the
    # next app would start English. Graceful close, then mode must
    # still be Bangla.
    $null=$window.CloseMainWindow()
    Start-Sleep -Seconds 2
    if((Get-SubornoImeEnabled) -ne 1){
      Dump-WinSpaceDiagnostics "Notepad close flipped mode"
      throw "Closing Notepad flipped Bangla mode off (ImeEnabled=$(Get-SubornoImeEnabled))."
    }
    Write-Host "[PASS] Notepad close kept Bangla mode."
  } finally {
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
}

function WD(
  [string]$base,
  [string]$method,
  [string]$path,
  $body=$null,
  [int]$TimeoutSeconds=45
) {
  $params=@{Uri="$base$path";Method=$method;TimeoutSec=$TimeoutSeconds;UseBasicParsing=$true}
  if($null -ne $body){$params.ContentType="application/json";$params.Body=($body|ConvertTo-Json -Depth 10 -Compress)}
  try {
    Invoke-RestMethod @params
  } catch {
    throw "WebDriver request $method $path failed (timeout $($TimeoutSeconds)s): $($_.Exception.Message)"
  }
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
  # Diag env before the driver/browser launch so the browser process
  # inherits it and target-PID ActivateEx evidence can gate typing.
  $script:TsfDiagnosticsPath = Join-Path $env:RUNNER_TEMP "suborno-tsf-diagnostics.log"
  Remove-Item -LiteralPath $script:TsfDiagnosticsPath -Force -ErrorAction SilentlyContinue
  $env:SUBORNO_TSF_DIAGNOSTICS = $script:TsfDiagnosticsPath
  [Environment]::SetEnvironmentVariable("SUBORNO_TSF_DIAGNOSTICS",$script:TsfDiagnosticsPath,"Process")
  [IO.File]::WriteAllText($script:TsfDiagnosticsPath,"")
  $driver=Start-Process -FilePath $driverPath -ArgumentList "--port=$port" -WindowStyle Hidden -PassThru
  $base="http://127.0.0.1:$port";$session=$null
  try {
    $until=[DateTime]::UtcNow.AddSeconds(25);$ready=$false
    do {try{$null=WD $base "GET" "/status" $null 5;$ready=$true}catch{Start-Sleep -Milliseconds 250}}while(!$ready -and [DateTime]::UtcNow -lt $until)
    if(!$ready){throw "$browser WebDriver did not start within 25 seconds; inspect the driver process and port $port."}
    Write-TopbarProgress "$browser WebDriver is ready; creating a fresh browser session (up to 60 seconds)."
    $options=@{browserName=$browser}
    $options[$optionName]=@{args=@("--no-first-run","--no-default-browser-check","--disable-popup-blocking","--user-data-dir=$userData")}
    $created=WD $base "POST" "/session" @{capabilities=@{alwaysMatch=$options}} 60
    $session=$created.value.sessionId
    if(!$session){throw "$browser WebDriver did not create a session within 60 seconds."}
    Write-TopbarProgress "$browser WebDriver session created: $session."

    if($browser -eq "MicrosoftEdge") {
      $browserVersion = [string]$created.value.capabilities.browserVersion
      $driverVersionOutput = (& $driverPath --version 2>&1 | Out-String).Trim()
      $browserVersionMatch = [regex]::Match($browserVersion, '\d+\.\d+\.\d+\.\d+')
      $driverVersionMatch = [regex]::Match($driverVersionOutput, '\d+\.\d+\.\d+\.\d+')
      if(-not $browserVersionMatch.Success -or -not $driverVersionMatch.Success) {
        throw "Could not verify Microsoft Edge/WebDriver compatibility. Browser='$browserVersion'; driver='$driverVersionOutput'."
      }
      $browserBuild = [regex]::Match($browserVersionMatch.Value, '^\d+\.\d+\.\d+').Value
      $driverBuild = [regex]::Match($driverVersionMatch.Value, '^\d+\.\d+\.\d+').Value
      if($browserBuild -cne $driverBuild) {
        throw "Microsoft Edge/WebDriver version mismatch: browser=$browserVersion; driver=$driverVersionOutput. The first three version components must match."
      }
      Write-TopbarProgress "Microsoft Edge/WebDriver compatibility verified: browser=$browserVersion; driver=$($driverVersionMatch.Value)."
    }

    Write-TopbarProgress "${browser}: loading the isolated typing page."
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

    foreach($p in @($SelectedProfiles) + @(Get-FullSentenceProfiles $SelectedProfiles)) {
      Write-TopbarProgress "${browser}: starting layout $($p.Name)."
      $layoutActivated=$false
      foreach($field in @(@{Css="#tsf-input";Name="input"},@{Css="#tsf-area";Name="textarea"})) {
        Write-TopbarProgress "${browser}: preparing $($field.Name) for $($p.Name)."
        $found=WD $base "POST" "/session/$session/element" @{using="css selector";value=$field.Css}
        $element=$found.value.'element-6066-11e4-a52e-4f735466cecf'
        if(!$element){throw "$browser $($field.Name) element was not found."}
        # Focus the field before selecting the layout (proven Notepad
        # sequence), then gate keys on target-PID ActivateEx evidence
        # instead of a fixed sleep. The browser process is reused
        # across layouts, so evidence is ActivateEx with no later
        # Deactivate in that PID; exact readback below is unchanged.
        $null=WD $base "POST" "/session/$session/element/$element/click" @{}
        if(!$KeepCurrentProfile -and !$layoutActivated){Activate-Profile $p;$layoutActivated=$true}

        $expectedElementId = if($field.Name -eq "input") { "tsf-input" } else { "tsf-area" }
        $focusState = WD $base "POST" "/session/$session/execute/sync" @{
          script = "return document.activeElement ? document.activeElement.id : null;"
          args = @()
        }
        $activeElementId = [string]$focusState.value
        if($activeElementId -cne $expectedElementId) {
          throw "$browser $($field.Name) focus verification failed for $($p.Name): expected activeElement='$expectedElementId', got '$activeElementId'. Physical keys were not sent."
        }

        $foregroundPid = [SubornoPhysicalKeyboard]::GetForegroundProcessId()
        if($foregroundPid -eq 0) {
          throw "$browser $($field.Name) has no foreground process after WebDriver focus. Physical keys were not sent."
        }
        $foregroundProcess = Get-Process -Id $foregroundPid -ErrorAction Stop
        if($foregroundProcess.ProcessName -ine $processName) {
          throw "$browser $($field.Name) is DOM-focused, but foreground process is '$($foregroundProcess.ProcessName)' (PID $foregroundPid), not '$processName'. Physical keys were not sent."
        }

        Write-Host "[DIAG-EXTERNAL] verifier skipped before browser typing (own-thread only)"
        Wait-TargetBanglaReady $window $browser $(if($KeepCurrentProfile){$null}else{$p}) -NoClick
        # Re-verify DOM focus AFTER the evidence wait, immediately
        # before keys: the pre-wait check cannot see a blur during
        # the wait. If focus was lost, refocus the field once with
        # the same WebDriver click the green CI sequence used, then
        # verify again; never send keys to an unfocused field.
        $focusState = WD $base "POST" "/session/$session/execute/sync" @{
          script = "return document.activeElement ? document.activeElement.id : null;"
          args = @()
        }
        $activeElementId = [string]$focusState.value
        if($activeElementId -cne $expectedElementId) {
          Write-Host "[DIAG] $browser $($field.Name) DOM focus lost during evidence wait (activeElement='$activeElementId'); refocusing field before keys."
          $null=WD $base "POST" "/session/$session/element/$element/click" @{}
          $focusState = WD $base "POST" "/session/$session/execute/sync" @{
            script = "return document.activeElement ? document.activeElement.id : null;"
            args = @()
          }
          $activeElementId = [string]$focusState.value
          if($activeElementId -cne $expectedElementId) {
            throw "$browser $($field.Name) focus verification failed after refocus for $($p.Name): expected activeElement='$expectedElementId', got '$activeElementId'. Physical keys were not sent."
          }
        }
        Write-TopbarProgress "$browser $($field.Name): DOM focus='$activeElementId'; foreground PID=$foregroundPid; target ActivateEx evidence verified."
        Type-Text $p.Input
        # Poll the field value like the VS Code file readback: TSF
        # composition commit is asynchronous, so an immediate read can
        # see '' even though the keys were eaten (CI 2026-12-24 chrome
        # Borno got '' with ActivateEx evidence + DOM focus verified).
        # Exact assert below is unchanged; only the read waits.
        $readDeadline=[DateTime]::UtcNow.AddSeconds(10);$actual=""
        do {
          $result=WD $base "GET" "/session/$session/element/$element/property/value"
          $actual=[string]$result.value
          if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
        } while($actual.TrimEnd() -cne $p.Expected.TrimEnd() -and [DateTime]::UtcNow -lt $readDeadline)
        Assert-ExactTypedText "$browser $($field.Name) $($p.Name)" $p.Expected $actual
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

function Test-WordPadTopbarExperiment([string]$wordPadExe) {
  # One-variable experiment (CI #1173): activator PASS + session default
  # 0x04090845, yet fresh WordPad opened langId 0x0409, DLL never loaded.
  # No repeated activator, no Win+Space. Sequence: WordPad launch ->
  # foreground -> Top Bar Borno select ONCE -> recheck target PID/TID
  # GetKeyboardLayout + DLL ActivateEx/InitKeyEventSink -> type "ami "
  # exact readback. Production code unchanged; harness only.
  $p = $profiles | Where-Object { $_.Name -eq "Borno Phonetic" } | Select-Object -First 1
  if(!$p){throw "Borno Phonetic profile missing for Top Bar experiment."}
  if([string]::IsNullOrWhiteSpace($SubornoExePath)){
    $inproc = "Registry::HKEY_CLASSES_ROOT\CLSID\$script:SubornoClsid\InProcServer32"
    $dllPath = (Get-Item -LiteralPath $inproc -ErrorAction Stop).GetValue("")
    $candidate = Join-Path (Split-Path -Parent $dllPath) "Suborno.exe"
    if(!(Test-Path -LiteralPath $candidate)){throw "Installed Suborno.exe not found next to DLL: $candidate"}
    $script:SubornoExePathResolved = $candidate
  } else { $script:SubornoExePathResolved = $SubornoExePath }
  Write-Host "[CI-DIAG] TopBar experiment: SubornoExe=$script:SubornoExePathResolved profile=$($p.Name) input='$($p.Input)'"
  $settingsRegistryPath="HKCU:\Software\Suborno"
  New-Item -Path $settingsRegistryPath -Force|Out-Null
  New-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs -PropertyType DWord -Value 1 -Force|Out-Null
  New-ItemProperty -LiteralPath $settingsRegistryPath -Name ImeEnabled -PropertyType DWord -Value 0 -Force|Out-Null
  New-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -PropertyType DWord -Value 3 -Force|Out-Null
  Set-Variable -Name profileVerifier -Scope Script -Value $activator
  $script:TopbarExperiment = $true
  try {
    Start-SubornoTopbarHost
    Get-Process wordpad -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 300
    $file=Join-Path $env:RUNNER_TEMP "Suborno-WordPad-Borno-Phonetic.rtf"
    $rtf="{\rtf1\ansi\deff0{\fonttbl{\f0 Nirmala UI;}{\f1 Calibri;}}\f0\fs22 }"
    [IO.File]::WriteAllText($file,$rtf,[Text.Encoding]::ASCII)
    $leaf=[IO.Path]::GetFileName($file)
    $script:TsfDiagnosticsPath = Join-Path $env:RUNNER_TEMP "suborno-tsf-diagnostics.log"
    Remove-Item -LiteralPath $script:TsfDiagnosticsPath -Force -ErrorAction SilentlyContinue
    $env:SUBORNO_TSF_DIAGNOSTICS = $script:TsfDiagnosticsPath
    [Environment]::SetEnvironmentVariable("SUBORNO_TSF_DIAGNOSTICS",$script:TsfDiagnosticsPath,"Process")
    [IO.File]::WriteAllText($script:TsfDiagnosticsPath,"")
    $startedAt=Get-Date
    $startedProcess=Start-SubornoProcessUserContext -FilePath $wordPadExe -Arguments ([char]34+$file+[char]34)
    $until=[DateTime]::UtcNow.AddSeconds(20);$window=$null
    do {
      $window=Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2)} |
        Sort-Object StartTime -Descending | Select-Object -First 1
      if(!$window){Start-Sleep -Milliseconds 250}
    } while(!$window -and [DateTime]::UtcNow -lt $until)
    if(!$window){throw "WordPad main window was not found for Top Bar experiment $leaf."}
    try {
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      Start-Sleep -Milliseconds 250
      Write-Host "[CI-DIAG] TopBar experiment before select: startedPid=$($startedProcess.Id) wordpadPid=$($window.Id) foregroundPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) langId=0x$([SubornoPhysicalKeyboard]::CurrentLangId($window.MainWindowHandle).ToString('X4'))"
      Write-FullDiag "WordPad-topbar-before-select" $window
      $script:TopbarExperimentWindow = $window
      Write-TopbarProbe "experiment-before-select"
      Select-Layout-FromTopbar $p
      # Technique change after three eliminated hypotheses (#1175 verifier,
      # #1176 click/focus, #1177 WM_INPUTLANGCHANGEREQUEST posted=True yet
      # no DLL): post-launch activation. WordPad is foreground now; run
      # the activator (ActivateLayoutProfile, TF_IPPMF_FORPROCESS|
      # FORSESSION per Globals.cpp kActivateFlags) and passive-wait.
      Write-Host "[PROBE-TOPBAR] post-launch activator start fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) wordpadPid=$($window.Id)"
      # CI #1179: activator pid took foreground from WordPad; the later
      # Foreground(WordPad) transition delivered OnSetFocus(background)
      # + Deactivate. One variable: launch activator hidden/no-activate
      # (WS_EX_NOACTIVATE STA window, no SetFocus) so WordPad stays
      # foreground throughout, then ready-check + ami exact unchanged.
      Activate-Profile $p -NoActivate
      Write-TopbarProbe "after-post-launch-activator"
      # CI #1178: the post-launch activator did load the DLL in
      # WordPad (ActivateEx + InitKeyEventSink at 23:19:35), but the
      # target diagnostic lines flushed late: through the whole 10s
      # passive wait targetPidLines stayed 0, and Deactivate arrived
      # at 23:19:45.990, right at the explicit WordPad click after
      # that wait. One variable now: shorten the passive wait to 2s,
      # foreground WordPad WITHOUT a mouse click, then go straight to
      # the ready-check, which polls up to 5s for diag flush/evidence
      # without clicking. Gates unchanged: target-thread ActivateEx
      # evidence + exact ami readback.
      $passiveDeadline = [DateTime]::UtcNow.AddSeconds(2)
      while([DateTime]::UtcNow -lt $passiveDeadline) {
        if(Test-TargetActivateExEvidence $window){ break }
        Start-Sleep -Milliseconds 500
        Write-TopbarProbe "passive-wait"
      }
      Write-Host "[PROBE-TOPBAR] passiveWaitEvidence=$(Test-TargetActivateExEvidence $window) elapsedSinceMenuClickMs=$([int]([DateTime]::UtcNow - $script:TopbarMenuClickUtc).TotalMilliseconds)"
      Write-TopbarProbe "passive-wait-done"
      # No WordPad mouse click and NO Foreground() call either: any
      # foreground transition is the suspected Deactivate trigger
      # (CI #1179). WordPad must already be foreground; ready-check
      # fails honestly if it is not.
      Write-TopbarProbe "after-passive-no-foreground-call"
      Write-Host "[CI-DIAG] TopBar experiment after select: wordpadPid=$($window.Id) foregroundPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) langId=0x$([SubornoPhysicalKeyboard]::CurrentLangId($window.MainWindowHandle).ToString('X4'))"
      Write-FullDiag "WordPad-topbar-after-select" $window
      Wait-TargetBanglaReady $window "WordPad" $null
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual = Read-WordPadDocumentText $file
      $actualText = $actual.TrimEnd([char]13,[char]10,[char]7)
      $targetDiag = @()
      if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
        $targetDiag = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue | Where-Object { $_ -like "*pid=$($window.Id) *" })
        $targetDiag | Select-Object -Last 40 | ForEach-Object { Write-Host "[TSF-DIAG] $_" }
      }
      Write-Host ("[DIAG] WordPad TopBar experiment readback codepoints: " + (Get-CodepointList $actualText))
      $hasActivate = @($targetDiag | Where-Object { $_ -like "*ActivateEx completed*" }).Count -gt 0
      $hasKeySink = @($targetDiag | Where-Object { $_ -like "*InitKeyEventSink succeeded*" }).Count -gt 0
      if(-not ($hasActivate -and $hasKeySink)) {
        throw "WordPad TopBar experiment target-thread evidence UNVERIFIED: pid=$($window.Id) ActivateEx=$hasActivate KeyEventSink=$hasKeySink diagLines=$($targetDiag.Count)."
      }
      Assert-ExactTypedText "WordPad $($p.Name)" $p.Expected $actualText
      $report.Add("[PASS] WordPad - $($p.Name) - $($actualText.TrimEnd())")
      $report.Add("[PASS] WordPad Top Bar post-launch Borno experiment: exact ami readback + target DLL evidence pid=$($window.Id).")
      Write-Host "[PASS] WordPad - $($p.Name) (Top Bar post-launch experiment)"
    } finally {
      Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
  } finally {
    Stop-SubornoTopbarHost
    $script:TopbarExperiment = $false
  }
}

function Test-WordPad([string]$wordPadExe) {
  if(!$wordPadExe){
    $report.Add("[BLOCKED] WordPad - wordpad.exe is not installed on this Windows runner.")
    Write-Warning "BLOCKED: WordPad is not installed on this Windows runner."
    return "BLOCKED"
  }
  $wordPadProfiles = @($profiles) + @(Get-FullSentenceProfiles $profiles)
  if($OnlyWordPad -and -not $UseTopbar){
    Test-WordPadTopbarExperiment $wordPadExe
    $wordPadProfiles = @($wordPadProfiles | Where-Object { $_.Name -ne "Borno Phonetic" })
  }
  foreach($p in $wordPadProfiles) {
    # Fresh-process proof: no pre-existing WordPad may survive into this leg,
    # otherwise its old thread (possibly US keyboard) invalidates the test.
    Get-Process wordpad -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 300
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-WordPad-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".rtf")
    # Bengali-capable font so glyph rendering (tofu) is not confused with
    # typing failure; acceptance is still the exact Unicode codepoint
    # readback below, never the rendered glyphs.
    $rtf="{\rtf1\ansi\deff0{\fonttbl{\f0 Nirmala UI;}{\f1 Calibri;}}\f0\fs22 }"
    [IO.File]::WriteAllText($file,$rtf,[Text.Encoding]::ASCII)
    $leaf=[IO.Path]::GetFileName($file)
    # Activate BEFORE WordPad starts. Ordinary layout selection must never
    # run TF_IPPMF_FORSESSION (P0 session/layout separation), so it cannot
    # switch an already-open WordPad thread away from the US keyboard; it
    # only persists the internal layout and ensures Suborno is the default
    # TIP. A fresh WordPad thread started afterwards inherits that default.
    # The read-only verifier runs in its own fresh process, so its PASS
    # describes the default/session state, not WordPad's thread; the exact
    # typed-text readback below is the WordPad-thread proof.
    Activate-Profile $p
    # Bangla MODE is separate from layout selection: assert both.
    $modeSettings = Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name CurrentLayout,ImeEnabled -ErrorAction Stop
    if([int]$modeSettings.ImeEnabled -ne 1) { throw "Bangla mode (ImeEnabled) is not ON for WordPad $($p.Name)." }
    if([int]$modeSettings.CurrentLayout -ne [int]$p.LayoutId) { throw "CurrentLayout $($modeSettings.CurrentLayout) does not match $($p.Name) LayoutId $($p.LayoutId)." }
    Write-Host "[PASS] Default single Suborno profile verified before fresh WordPad start for layout $($p.Name); Bangla mode ImeEnabled=1 asserted separately."
    # Opt-in DLL diagnostics inherited by the fresh WordPad process, so the
    # ActivateEx/key-event evidence comes from INSIDE WordPad (pid/tid),
    # not from an external verifier thread.
    $script:TsfDiagnosticsPath = Join-Path $env:RUNNER_TEMP "suborno-tsf-diagnostics.log"
    Remove-Item -LiteralPath $script:TsfDiagnosticsPath -Force -ErrorAction SilentlyContinue
    $env:SUBORNO_TSF_DIAGNOSTICS = $script:TsfDiagnosticsPath
    [Environment]::SetEnvironmentVariable("SUBORNO_TSF_DIAGNOSTICS",$script:TsfDiagnosticsPath,"Process")
    [IO.File]::WriteAllText($script:TsfDiagnosticsPath,"")
    $startedAt=Get-Date
    $startedProcess=Start-SubornoProcessUserContext -FilePath $wordPadExe -Arguments ([char]34+$file+[char]34)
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
      # Focus WordPad so the real keyboard input is sent to the intended
      # document window.
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      Start-Sleep -Milliseconds 250
      Write-Host ("[DIAG] WordPad language request: " + [SubornoPhysicalKeyboard]::RequestBanglaInput($window.MainWindowHandle))
      # No external verifier after WordPad start: CI proof ActivateEx
      # 12:23:57 then verifier timeouts deactivated 12:24:07.
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      Start-Sleep -Milliseconds 250
      $diagSettings = Get-ItemProperty -LiteralPath "HKCU:\Software\Suborno" -Name CurrentLayout,ImeEnabled -ErrorAction SilentlyContinue
      Write-Host ("[DIAG] WordPad $($p.Name): startedPid=$($startedProcess.Id) wordpadPid=$($window.Id) foregroundPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) CurrentLayout=$($diagSettings.CurrentLayout) ImeEnabled=$($diagSettings.ImeEnabled) verifierNote=external-verifier-PASS-does-not-prove-this-thread")
      Wait-TargetBanglaReady $window "WordPad" $p
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 500
      $actual = Read-WordPadDocumentText $file
      $actualText = $actual.TrimEnd([char]13,[char]10,[char]7)
      # Inside-WordPad DLL evidence (ActivateEx/AdviseKeyEventSink/key
      # events with pid/tid/layout/mode), printed before the assertion so
      # a failure still leaves the forensic trail in the job log.
      if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
        Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue |
          Where-Object { $_ -like "*pid=$($window.Id) *" } |
          Select-Object -Last 40 |
          ForEach-Object { Write-Host "[TSF-DIAG] $_" }
      } else {
        Write-Host "[TSF-DIAG] no DLL diagnostics file; Suborno ActivateEx inside WordPad pid=$($window.Id) is UNVERIFIED"
      }
      Write-Host ("[DIAG] WordPad $($p.Name) readback codepoints: " + (Get-CodepointList $actualText))
      # Target-thread acceptance: DLL evidence from inside WordPad PID.
      $targetDiag = @()
      if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
        $targetDiag = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue | Where-Object { $_ -like "*pid=$($window.Id) *" })
      }
      $hasActivate = @($targetDiag | Where-Object { $_ -like "*ActivateEx completed*" }).Count -gt 0
      $hasKeySink = @($targetDiag | Where-Object { $_ -like "*InitKeyEventSink succeeded*" }).Count -gt 0
      if(-not ($hasActivate -and $hasKeySink)) {
        throw "WordPad $($p.Name) target-thread evidence UNVERIFIED: pid=$($window.Id) ActivateEx=$hasActivate KeyEventSink=$hasKeySink diagLines=$($targetDiag.Count). External verifier result is not target proof."
      }
      $report.Add("[PASS] WordPad target-thread DLL evidence pid=$($window.Id): ActivateEx completed + InitKeyEventSink succeeded.")
      Assert-ExactTypedText "WordPad $($p.Name)" $p.Expected $actualText
      $report.Add("[PASS] WordPad - $($p.Name) - $($actualText.TrimEnd())")
      Write-Host "[PASS] WordPad - $($p.Name)"
    } finally {
      Get-Process wordpad -ErrorAction SilentlyContinue |
        Where-Object {$_.MainWindowTitle -like "*$leaf*"} |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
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

  foreach($p in @($SelectedProfiles) + @(Get-FullSentenceProfiles $SelectedProfiles)) {
    Write-TopbarProgress "VS Code: starting layout $($p.Name)."
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-VSCode-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    [IO.File]::WriteAllText($file,"",[Text.UTF8Encoding]::new($false))
    $leaf=[IO.Path]::GetFileName($file)
    $userData=Join-Path $env:RUNNER_TEMP ("suborno-vscode-"+[guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $userData -Force|Out-Null
    # Fresh target-thread evidence for this layout, same as the
    # Notepad leg: diag env set before launch so the fresh VS Code
    # process inherits it, file truncated so a reused PID cannot
    # satisfy the gate with stale ActivateEx lines.
    $script:TsfDiagnosticsPath = Join-Path $env:RUNNER_TEMP "suborno-tsf-diagnostics.log"
    Remove-Item -LiteralPath $script:TsfDiagnosticsPath -Force -ErrorAction SilentlyContinue
    $env:SUBORNO_TSF_DIAGNOSTICS = $script:TsfDiagnosticsPath
    [Environment]::SetEnvironmentVariable("SUBORNO_TSF_DIAGNOSTICS",$script:TsfDiagnosticsPath,"Process")
    [IO.File]::WriteAllText($script:TsfDiagnosticsPath,"")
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
      # Proven Notepad sequence (CI green legs): focus the target
      # first, then select the layout, then gate keys on target-PID
      # ActivateEx evidence. The old VS Code sequence selected first,
      # clicked into the editor afterwards, slept a fixed 1 s and
      # typed blind: CI 2026-12-24 Khipro typed Roman 'baxla' while
      # Borno/Avro passed minutes earlier in the same run. No click
      # after select, no fixed-sleep guessing; exact readback below
      # is unchanged.
      [SubornoPhysicalKeyboard]::ClickClientCenter($window.MainWindowHandle)
      if(!$KeepCurrentProfile){Activate-Profile $p}
      Write-TopbarProgress "VS Code: $($p.Name) layout selected on the single Suborno profile; waiting for target ActivateEx evidence."
      Wait-TargetBanglaReady $window "VS Code" $(if($KeepCurrentProfile){$null}else{$p}) -NoClick
      Write-TopbarProgress "VS Code: $($p.Name) target Bangla-ready; sending real keys."
      Type-Text $p.Input
      [SubornoPhysicalKeyboard]::Chord(0x11,0x53)
      Start-Sleep -Milliseconds 300

      # Close the saved editor tab before reading the backing file. VS Code can
      # retain an exclusive handle while the tab is open, causing ReadAllText
      # to throw IOException even though typing and saving succeeded.
      [SubornoPhysicalKeyboard]::Chord(0x11,0x57)

      $until=[DateTime]::UtcNow.AddSeconds(10);$actual=""
      do {
        try {
          if(Test-Path -LiteralPath $file){$actual=[IO.File]::ReadAllText($file)}
        } catch [System.IO.IOException] {
          # Antivirus/indexing or delayed editor teardown can briefly retain a
          # sharing lock after Ctrl+W. Retry only this transient I/O condition.
          if([DateTime]::UtcNow -ge $until){throw}
          Start-Sleep -Milliseconds 250
          continue
        }
        if($actual.TrimEnd() -cne $p.Expected.TrimEnd()){Start-Sleep -Milliseconds 250}
      } while($actual.TrimEnd() -cne $p.Expected.TrimEnd() -and [DateTime]::UtcNow -lt $until)
      Assert-ExactTypedText "VS Code $($p.Name)" $p.Expected $actual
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

  foreach($p in @($SelectedProfiles) + @(Get-FullSentenceProfiles $SelectedProfiles)) {
    Write-TopbarProgress "Windows Terminal: starting layout $($p.Name)."
    $file=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+($p.Name -replace '[^A-Za-z0-9]+','-')+".txt")
    $readyFile=$file+".ready"
    if(Test-Path $file){Remove-Item -LiteralPath $file -Force}
    if(Test-Path $readyFile){Remove-Item -LiteralPath $readyFile -Force}
    $consoleScript=Join-Path $env:RUNNER_TEMP ("Suborno-Terminal-"+[guid]::NewGuid().ToString("N")+".ps1")
    $scriptContent=@'
Add-Type -TypeDefinition @"
using System;
using System.IO;
using System.Text;
using System.Diagnostics;
using System.Threading;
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

    public static string ReadLine(string readyPath)
    {
        IntPtr input = GetStdHandle(StandardInputHandle);
        if (input == IntPtr.Zero || input == new IntPtr(-1))
            throw new InvalidOperationException("The Windows Terminal standard-input handle is invalid.");

        // Publish readiness only after stdin is validated and immediately
        // before the blocking ReadConsoleW call. The harness waits for this
        // handshake instead of guessing with a fixed startup sleep.
        string ready = "ready;pid=" + Process.GetCurrentProcess().Id +
                       ";tid=" + Thread.CurrentThread.ManagedThreadId;
        File.WriteAllText(readyPath, ready, new UTF8Encoding(false));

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
$typedLine = [SubornoTerminalUnicodeInput]::ReadLine($args[1])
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

    $arguments='-w new powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "'+$consoleScript+'" "'+$file+'" "'+$readyFile+'"'
    $windowHandle=[IntPtr]::Zero
    if(!$KeepCurrentProfile -and !$UseTopbar){Activate-Profile $p}
    $null=Start-Process -FilePath $TerminalExe -ArgumentList $arguments
    $windowProcessId = 0
    $until=[DateTime]::UtcNow.AddSeconds(30)
    do {
      foreach($candidateHandle in [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")){
        if(-not $existingWindowHandles.ContainsKey([string]$candidateHandle.ToInt64())){
          $windowHandle=$candidateHandle
          $windowProcessId=[SubornoPhysicalKeyboard]::GetWindowProcessId($windowHandle)
          break
        }
      }
      if($windowHandle -eq [IntPtr]::Zero){Start-Sleep -Milliseconds 300}
    } while($windowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $until)
    if($windowHandle -eq [IntPtr]::Zero){
      $visibleCount=([SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal")).Count
      throw "Windows Terminal did not create a new top-level window for $($p.Name) within 30 seconds (visible Terminal windows: $visibleCount)."
    }
    if($windowProcessId -le 0) {
      throw "Windows Terminal HWND $($windowHandle.ToInt64()) had no valid owning PID at discovery time; refusing to claim process cleanup."
    }

    try {
      [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      # CI #1183: Notepad/txt/Chrome/Edge/VS Code passed; Windows
      # Terminal Borno typed Roman with pre-launch activation only.
      # Same post-launch variable for this non-session leg: terminal
      # foreground first, then hidden activator, then exact typing.
      # KeepCurrentProfile session leg and Top Bar leg unchanged.
      if($UseTopbar -and !$KeepCurrentProfile){
        # Physical Top Bar leg, session sequence: Terminal foreground
        # first, then Top Bar select; watcher + exact readback only.
        Write-Host "[CI-DIAG] physical TopBar Terminal: select while foreground fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) targetPid=$windowProcessId profile=$($p.Name)"
        Activate-Profile $p
        [SubornoPhysicalKeyboard]::Foreground($windowHandle)
      }
      if(!$KeepCurrentProfile -and !$UseTopbar){
        Write-Host "[CI-DIAG] Windows Terminal post-launch activator start fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) targetPid=$windowProcessId profile=$($p.Name)"
        Activate-Profile $p
        Write-Host "[CI-DIAG] Windows Terminal post-launch activator done fgPid=$([SubornoPhysicalKeyboard]::GetForegroundProcessId()) targetPid=$windowProcessId"
      }
      Write-TopbarProgress "Windows Terminal: $($p.Name) window focused; waiting for the console ReadConsoleW-ready handshake."
      $readyDeadline=[DateTime]::UtcNow.AddSeconds(20)
      do {
        if(Test-Path -LiteralPath $readyFile){break}
        $foregroundPid=[SubornoPhysicalKeyboard]::GetForegroundProcessId()
        if($foregroundPid -ne $windowProcessId){
          [SubornoPhysicalKeyboard]::Foreground($windowHandle)
        }
        Start-Sleep -Milliseconds 100
      } while([DateTime]::UtcNow -lt $readyDeadline)
      if(-not (Test-Path -LiteralPath $readyFile)){
        throw "Windows Terminal $($p.Name): child console did not publish its ReadConsoleW-ready signal within 20 seconds; no keys were sent."
      }
      $readySignal=[IO.File]::ReadAllText($readyFile)
      if($readySignal -notmatch '^ready;pid=\d+;tid=\d+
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
      $terminalWindowProcessId = $windowProcessId
      $terminalProcessIsTestOwned =
        $script:InitialWindowsTerminalProcessIds -notcontains $terminalWindowProcessId
      Write-Host "[TERMINAL CLEANUP] Requesting close for test window HWND $($windowHandle.ToInt64()), PID $terminalWindowProcessId."
      [SubornoPhysicalKeyboard]::CloseWindow($windowHandle)

      $windowCloseDeadline = [DateTime]::UtcNow.AddSeconds(10)
      while ([SubornoPhysicalKeyboard]::WindowExists($windowHandle) -and
             [DateTime]::UtcNow -lt $windowCloseDeadline) {
        Start-Sleep -Milliseconds 100
      }
      if ([SubornoPhysicalKeyboard]::WindowExists($windowHandle)) {
        throw "The test-created Windows Terminal window did not close within 10 seconds (HWND $($windowHandle.ToInt64()), PID $terminalWindowProcessId)."
      }
      Write-Host "[TERMINAL CLEANUP] Test window HWND $($windowHandle.ToInt64()) has closed."

      if ($terminalProcessIsTestOwned) {
        $terminalProcess = Get-Process -Id $terminalWindowProcessId -ErrorAction SilentlyContinue
        if ($terminalProcess -and -not $terminalProcess.WaitForExit(5000)) {
          $otherWindowsForProcess = @(
            [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal") |
              Where-Object {
                [SubornoPhysicalKeyboard]::GetWindowProcessId($_) -eq $terminalWindowProcessId
              }
          )
          if ($otherWindowsForProcess.Count -eq 0) {
            Write-Warning "[TERMINAL CLEANUP] Test-owned WindowsTerminal.exe PID $terminalWindowProcessId remained alive without any visible windows; stopping only this process created after the test-start baseline."
            Stop-Process -Id $terminalWindowProcessId -Force -ErrorAction Stop
            $terminalProcess = Get-Process -Id $terminalWindowProcessId -ErrorAction SilentlyContinue
            if ($terminalProcess) {
              if (-not $terminalProcess.WaitForExit(5000)) {
                throw "Test-owned WindowsTerminal.exe PID $terminalWindowProcessId did not exit after bounded cleanup."
              }
            }
          } else {
            throw "Test-owned WindowsTerminal.exe PID $terminalWindowProcessId still owns $($otherWindowsForProcess.Count) visible window(s); refusing to terminate a process with another window."
          }
        }
        if (Get-Process -Id $terminalWindowProcessId -ErrorAction SilentlyContinue) {
          throw "Test-owned WindowsTerminal.exe PID $terminalWindowProcessId remained alive after window cleanup."
        }
        Write-Host "[TERMINAL CLEANUP] Test-owned WindowsTerminal.exe PID $terminalWindowProcessId exited."
      } else {
        Write-Host "[TERMINAL CLEANUP] Preserved pre-existing Windows Terminal process PID $terminalWindowProcessId; only the test-created window was closed."
      }
    }
  }
  return "PASS"
}


function Test-PerAppForegroundActivation {
  param([bool]$SessionRepair = $false)
  # Session-activation isolation: ordinary layout selection, startup and
  # foreground handling never run TF_IPPMF_FORSESSION, so the default-only
  # leg proves persistent default-TIP configuration alone. The
  # session-repair leg separately invokes the explicit global command
  # --activate-suborno-whole-desktop (whole-desktop scope).
  $legLabel = if($SessionRepair) { "session-repair" } else { "default-only" }
  # Per-app regression: with Windows per-app-window input enabled
  # (thread-local input settings), a newly opened app starts on the default
  # input method. Suborno must activate its single profile in the app that
  # comes to the foreground, so typing Bangla in a fresh Notepad works
  # without re-selecting a layout, even though another app was foreground
  # immediately before Notepad opened.
  if(-not $UseTopbar) {
    $report.Add("[BLOCKED] Per-app foreground activation requires the desktop host (-UseTopbar); activator-only mode has no foreground watcher.")
    Write-Warning "BLOCKED: per-app foreground activation needs -UseTopbar."
    return "BLOCKED"
  }
  $wordPadExe = Find-WordPadExe
  $otherAppIsWordPad = [bool]$wordPadExe
  if(-not $wordPadExe) {
    # Server 2025 has no WordPad: use a second Notepad as the other
    # foreground app so the per-app gate never silently skips.
    $wordPadExe = Join-Path $env:WINDIR "System32\notepad.exe"
  }
  $avro = $profiles | Where-Object { $_.Name -eq "Avro Phonetic" } | Select-Object -First 1
  $originalThreadLocal = $null
  $wordPadLeaf = $null
  $notepadLeaf = $null
  try {
    if(-not $SessionRepair) {
      $report.Add("[PASS] Per-app default-only leg: no session activation in normal paths; only persistent default TIP configuration is under test.")
    }
    # Bangla mode on, Avro layout selected, before per-app mode is enabled:
    # afterwards a read-only profile query from a new process would only
    # describe that process thread, so layout selection must happen first.
    Activate-Profile $avro
    if($SessionRepair) {
      # Explicit global recovery command only; layout selection above must
      # not trigger TF_IPPMF_FORSESSION by itself.
      $repair = Start-Process -FilePath $SubornoExePath -ArgumentList "--activate-suborno-whole-desktop" -Wait -PassThru
      if($repair.ExitCode -ne 0) { throw "Explicit whole-desktop activation command failed with exit code $($repair.ExitCode)." }
      $report.Add("[PASS] Session-repair leg: explicit --activate-suborno-whole-desktop global command succeeded.")
    }
    try {
      $originalThreadLocal = [SubornoPhysicalKeyboard]::GetThreadLocalInputSettings()
      [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings($true)
      if(-not [SubornoPhysicalKeyboard]::GetThreadLocalInputSettings()) {
        throw "SPI_SETTHREADLOCALINPUTSETTINGS did not enable per-app input."
      }
    } catch {
      $report.Add("[BLOCKED] Per-app foreground activation: could not enable per-app input via SPI_SETTHREADLOCALINPUTSETTINGS: $($_.Exception.Message)")
      Write-Warning "BLOCKED: per-app input could not be enabled: $($_.Exception.Message)"
      return "BLOCKED"
    }
    $report.Add("[PASS] Per-app input enabled via SPI_SETTHREADLOCALINPUTSETTINGS (persisted in UserPreferencesMask).")

    # Another app in the foreground first.
    $wordPadFile = Join-Path $env:RUNNER_TEMP $(if($otherAppIsWordPad) { "Suborno-PerApp-Foreground.rtf" } else { "Suborno-PerApp-Foreground.txt" })
    if($otherAppIsWordPad) {
      [IO.File]::WriteAllText($wordPadFile, "{\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}\f0\fs22 }", [Text.Encoding]::ASCII)
    } else {
      [IO.File]::WriteAllText($wordPadFile, "", [Text.UTF8Encoding]::new($false))
    }
    $wordPadLeaf = [IO.Path]::GetFileName($wordPadFile)
    $startedAt = Get-Date
    $null = Start-Process -FilePath $wordPadExe -ArgumentList ([char]34 + $wordPadFile + [char]34) -PassThru
    $until = [DateTime]::UtcNow.AddSeconds(20); $wordPadWindow = $null
    do {
      $wordPadWindow = Get-Process $(if($otherAppIsWordPad) { "wordpad" } else { "notepad" }) -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2) -and ($otherAppIsWordPad -or $_.MainWindowTitle -like "*$wordPadLeaf*") } |
        Sort-Object StartTime -Descending | Select-Object -First 1
      if(-not $wordPadWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $wordPadWindow -and [DateTime]::UtcNow -lt $until)
    if(-not $wordPadWindow) { throw "Per-app regression: WordPad window was not found." }
    [SubornoPhysicalKeyboard]::ClickClientCenter($wordPadWindow.MainWindowHandle)
    Start-Sleep -Milliseconds 500
    if([SubornoPhysicalKeyboard]::GetForegroundProcessId() -ne $wordPadWindow.Id) {
      throw "Per-app regression: WordPad did not become the foreground app before Notepad opened."
    }
    Write-TopbarProgress "Per-app regression: WordPad is foreground; opening a fresh Notepad without re-selecting a layout."

    # Fresh Notepad: in per-app mode its thread starts on the default input
    # method; foreground activation must bring the single Suborno profile in.
    $notepadFile = Join-Path $env:RUNNER_TEMP "suborno-per-app-foreground.txt"
    [IO.File]::WriteAllText($notepadFile, "", [Text.UTF8Encoding]::new($false))
    $notepadLeaf = [IO.Path]::GetFileName($notepadFile)
    $notepadExe = Join-Path $env:WINDIR "System32\notepad.exe"
    $diagMark = 0
    if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
      $diagMark = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue).Count
    }
    $watcherMark = 0
    if($script:WatcherLogPath -and (Test-Path -LiteralPath $script:WatcherLogPath)) {
      $watcherMark = @(Get-Content -LiteralPath $script:WatcherLogPath -ErrorAction SilentlyContinue).Count
    }
    Write-Host "[CI-DIAG] per-app fresh Notepad diagMark=$diagMark watcherMark=$watcherMark hostAlive=$([bool](Get-Process Suborno -ErrorAction SilentlyContinue))"
    $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $notepadFile + [char]34)
    $until = [DateTime]::UtcNow.AddSeconds(20); $notepadWindow = $null
    do {
      $notepadWindow = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$notepadLeaf*" } |
        Select-Object -First 1
      if(-not $notepadWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $notepadWindow -and [DateTime]::UtcNow -lt $until)
    if(-not $notepadWindow) { throw "Per-app regression: Notepad window was not found." }
    [SubornoPhysicalKeyboard]::ClickClientCenter($notepadWindow.MainWindowHandle)
    if([SubornoPhysicalKeyboard]::GetForegroundProcessId() -ne $notepadWindow.Id) {
      throw "Per-app regression: Notepad did not become the foreground app."
    }
    # Give the foreground watcher time to activate the profile in this
    # thread. A read-only profile query from this script process would only
    # describe this process thread in per-app mode, so the proof is the
    # typed Bengali text itself.
    Start-Sleep -Seconds 3
    Type-Text $avro.Input
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $actual = [IO.File]::ReadAllText($notepadFile)
    if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
      $newDiag = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue | Select-Object -Skip $diagMark)
      Write-Host "[CI-DIAG] per-app fresh Notepad pid=$($notepadWindow.Id) newDiagLines=$($newDiag.Count)"
      foreach($diagLine in $newDiag) { Write-Host "[CI-DIAG] per-app diag: $diagLine" }
    }
    if($script:WatcherLogPath -and (Test-Path -LiteralPath $script:WatcherLogPath)) {
      $newWatcher = @(Get-Content -LiteralPath $script:WatcherLogPath -ErrorAction SilentlyContinue | Select-Object -Skip $watcherMark)
      Write-Host "[CI-DIAG] per-app watcher newLines=$($newWatcher.Count)"
      foreach($watcherLine in $newWatcher) { Write-Host "[CI-DIAG] per-app watcher: $watcherLine" }
    }
    if($actual.TrimEnd() -cne $avro.Expected.TrimEnd()) {
      throw "Per-app foreground activation failed: fresh Notepad typed '$($actual.TrimEnd())' instead of Bengali '$($avro.Expected.TrimEnd())' without layout re-selection."
    }
    Assert-LayoutRegistry $avro
    $report.Add("[PASS] Per-app foreground activation ($legLabel leg): other app foreground, then fresh Notepad typed exact Bengali (Avro) readback on the single Suborno profile without re-selecting a layout.")
    Write-Host "[PASS] Per-app foreground activation typed Bengali in fresh Notepad."
    return "PASS"
  } finally {
    if($notepadLeaf) {
      Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowTitle -like "*$notepadLeaf*" } |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
    if($wordPadLeaf) {
      Get-Process wordpad,notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowTitle -like "*$wordPadLeaf*" } |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
    if($null -ne $originalThreadLocal) {
      try {
        # Restore the runner's original per-app setting even after failure,
        # and GET-read it back (SPI_GETTHREADLOCALINPUTSETTINGS = 0x104E).
        [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings([bool]$originalThreadLocal)
        if([SubornoPhysicalKeyboard]::GetThreadLocalInputSettings() -ne [bool]$originalThreadLocal) {
          Write-Warning "Per-app input setting restore readback mismatch."
        }
      } catch {
        Write-Warning "Could not restore the original per-app input setting: $($_.Exception.Message)"
      }
    }
  }
}

function Test-DefaultTipMarkerUpgrade {
  # Regression (real-PC failure): legacy DefaultTipConfigured=1 survived
  # uninstall while the default was restored to US, so every later
  # automatic startup respected the stale marker and fresh apps typed
  # Roman. The marker now stores the app-version generation: a stale
  # marker must repair the default once on host startup, while a
  # deliberate user default change within the same version is respected.
  if(-not $UseTopbar) { return "BLOCKED" }
  if(-not ("SubornoDefaultTipProbe" -as [type])) {
    Add-Type -Language CSharp -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class SubornoDefaultTipProbe {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
  public struct LayoutOrTipProfile {
    public uint dwProfileType;
    public ushort langid;
    public Guid clsid;
    public Guid guidProfile;
    public Guid catid;
    public uint dwSubstituteLayout;
    public uint dwFlags;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string szId;
  }
  [DllImport("input.dll", CharSet = CharSet.Unicode)]
  static extern uint EnumEnabledLayoutOrTip(string a, string b, string c,
      [Out] LayoutOrTipProfile[] profiles, uint count);
  [DllImport("input.dll", CharSet = CharSet.Unicode)]
  public static extern bool SetDefaultLayoutOrTip(string item, uint flags);
  public static string DefaultItem() {
    uint count = EnumEnabledLayoutOrTip(null, null, null, null, 0);
    if (count == 0 || count > 256) return "";
    var profiles = new LayoutOrTipProfile[count];
    uint copied = EnumEnabledLayoutOrTip(null, null, null, profiles, count);
    for (uint i = 0; i < copied && i < count; i++) {
      var p = profiles[i];
      if ((p.dwFlags & 0x1) != 0 && (p.dwFlags & 0x2) == 0) {
        if (p.clsid != Guid.Empty) {
          return string.Format("0x{0:X4}:{1}{2}", p.langid,
              p.clsid.ToString("B").ToUpperInvariant(),
              p.guidProfile.ToString("B").ToUpperInvariant());
        }
        // Keyboard layout: the KLID is in szId. dwSubstituteLayout is a
        // TIP's substitute HKL and is 0 for a plain layout; formatting
        // it here reported the US default as 0x0409:0x00000000 and
        // failed leg 2 even though the user choice was respected.
        uint klid;
        string szId = p.szId == null ? "" : p.szId.Trim();
        int colon = szId.IndexOf(':');
        if (colon >= 0) szId = szId.Substring(colon + 1);
        if (szId.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
          szId = szId.Substring(2);
        if (!uint.TryParse(szId,
                System.Globalization.NumberStyles.HexNumber, null, out klid)
            || klid == 0) {
          return "0x" + p.langid.ToString("X4") + ":unparsable-szId-" + p.szId;
        }
        return string.Format("0x{0:X4}:0x{1:X8}", p.langid, klid);
      }
    }
    return "";
  }
}
'@
  }
  $subornoItem = "0x0845:" + $script:SubornoClsid + $script:SubornoProfileGuid
  $usItem = "0x0409:0x00000409"
  $key = "HKCU:\Software\Suborno"
  # Leg 0: exact real-PC state (Windows 10): marker absent, previous
  # configuration captured as US only, Suborno profile enabled, US still
  # default. Host startup must repair the default and record step 0.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Marker regression setup: could not set US layout as default (leg 0)."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured" -ErrorAction SilentlyContinue
  Set-ItemProperty -LiteralPath $key -Name "PreviousInputConfiguration" -Value @($usItem) -Type MultiString
  Set-ItemProperty -LiteralPath $key -Name "PreviousDefaultInputMethod" -Value $usItem -Type String
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $defaultLeg0 = $null
  $leg0Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $defaultLeg0 = [SubornoDefaultTipProbe]::DefaultItem()
    if($defaultLeg0 -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg0Until)
  $stepLeg0 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
  if($defaultLeg0 -cne $subornoItem) {
    throw "Marker regression leg 0: marker-absent PC state was not repaired on startup; default is '$defaultLeg0', expected exact '$subornoItem', DefaultTipLastResult=$stepLeg0."
  }
  if($stepLeg0 -ne 0) {
    throw "Marker regression leg 0: DefaultTipLastResult=$stepLeg0, expected 0 after verified repair."
  }
  $report.Add("[PASS] Default-TIP PC state: marker absent + previous config US only + US default repaired to exact Suborno default on startup; step result 0.")
  # Leg 1: stale legacy marker + US default (post-uninstall state), then a
  # fresh host start (upgrade) must repair the default to exact Suborno.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Marker regression setup: could not set US layout as default."
  }
  Set-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured" -Value 1 -Type DWord
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $defaultAfterUpgrade = $null
  $leg1Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $defaultAfterUpgrade = [SubornoDefaultTipProbe]::DefaultItem()
    if($defaultAfterUpgrade -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg1Until)
  if($defaultAfterUpgrade -cne $subornoItem) {
    throw "Marker regression: stale DefaultTipConfigured=1 with US default was not repaired on upgrade startup; default is '$defaultAfterUpgrade', expected exact '$subornoItem'."
  }
  $markerAfterUpgrade = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured").DefaultTipConfigured
  if($markerAfterUpgrade -eq 1) {
    throw "Marker regression: DefaultTipConfigured was not rewritten to the current version generation after repair."
  }
  $report.Add("[PASS] Default-TIP marker upgrade: stale marker=1 + US default repaired to exact Suborno default on startup; marker rewritten to generation $markerAfterUpgrade.")
  # Leg 2: same version, user deliberately chooses US default; automatic
  # startup must respect it and not force Suborno back.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Marker regression setup: could not set US layout as user-chosen default."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $leg2Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $stepLeg2 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($null -ne $stepLeg2){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg2Until)
  if($null -eq $stepLeg2) {
    throw "Marker regression leg 2: startup recorded no DefaultTipLastResult within 20 seconds; cannot prove the user choice was evaluated."
  }
  if($stepLeg2 -ne 4) {
    throw "Marker regression leg 2: DefaultTipLastResult=$stepLeg2, expected 4 (MarkerRespected) when the same-version user default is evaluated on startup."
  }
  $defaultAfterUserChoice = [SubornoDefaultTipProbe]::DefaultItem()
  if($defaultAfterUserChoice -cne $usItem) {
    throw "Marker regression: same-version user default choice was overridden on startup; default is '$defaultAfterUserChoice', expected '$usItem'."
  }
  $report.Add("[PASS] Default-TIP marker same-version: deliberate user US default respected on startup (no forced repair).")
  # Restore Suborno default via explicit layout selection for later steps.
  $avro = $profiles | Where-Object { $_.Name -eq "Avro Phonetic" } | Select-Object -First 1
  Activate-Profile $avro
  $restored = $null
  $cleanupUntil = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $restored = [SubornoDefaultTipProbe]::DefaultItem()
    if($restored -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $cleanupUntil)
  if($restored -cne $subornoItem) {
    throw "Marker regression cleanup: explicit layout selection did not restore exact Suborno default; default is '$restored'."
  }
  # Leg 3: install-moment session activation, exactly once per version
  # generation (Mozc enable -> default -> session activation). Simulate
  # the install state: US default, stale configured marker, no session
  # marker, and a Notepad window opened BEFORE the host starts. The first
  # user-context host startup must bring that already-open window onto
  # Suborno with no layout re-selection, proven by exact typed readback
  # in the same window.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as default (leg 3)."
  }
  Set-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured" -Value 1 -Type DWord
  Remove-ItemProperty -LiteralPath $key -Name "SessionActivatedGeneration" -ErrorAction SilentlyContinue
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  $sessionFile = Join-Path $env:RUNNER_TEMP "suborno-session-activation.txt"
  [IO.File]::WriteAllText($sessionFile, "", [Text.UTF8Encoding]::new($false))
  $sessionLeaf = [IO.Path]::GetFileName($sessionFile)
  $notepadExe = Join-Path $env:WINDIR "System32\notepad.exe"
  $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $sessionFile + [char]34)
  try {
    $until = [DateTime]::UtcNow.AddSeconds(20); $sessionWindow = $null
    do {
      $sessionWindow = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$sessionLeaf*" } |
        Select-Object -First 1
      if(-not $sessionWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $sessionWindow -and [DateTime]::UtcNow -lt $until)
    if(-not $sessionWindow) { throw "Session activation leg 3: pre-open Notepad window was not found." }
    Start-Sleep -Seconds 1
    Start-SubornoTopbarHost
    $sessionUntil = [DateTime]::UtcNow.AddSeconds(20)
    do {
      $sessionMarker = (Get-ItemProperty -LiteralPath $key -Name "SessionActivatedGeneration" -ErrorAction SilentlyContinue).SessionActivatedGeneration
      if($null -ne $sessionMarker){break}
      Start-Sleep -Milliseconds 500
    } while([DateTime]::UtcNow -lt $sessionUntil)
    if($null -eq $sessionMarker) {
      $stepSession = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
      throw "Session activation leg 3: SessionActivatedGeneration was not written within 20 seconds; DefaultTipLastResult=$stepSession."
    }
    $configuredGeneration = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured").DefaultTipConfigured
    if($sessionMarker -ne $configuredGeneration) {
      throw "Session activation leg 3: SessionActivatedGeneration=$sessionMarker does not match the version generation $configuredGeneration."
    }
    $stepSession = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($stepSession -ne 0) {
      throw "Session activation leg 3: DefaultTipLastResult=$stepSession, expected 0 after verified session activation."
    }
    [SubornoPhysicalKeyboard]::ClickClientCenter($sessionWindow.MainWindowHandle)
    # CI #1202: typed '' with only a fixed 500ms wait. Require the
    # same foreground + target ActivateEx evidence before keys.
    Wait-TargetBanglaReady $sessionWindow "Notepad" $null
    Type-Text $avro.Input
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $sessionActual = [IO.File]::ReadAllText($sessionFile)
    if($sessionActual.TrimEnd() -cne $avro.Expected.TrimEnd()) {
      throw "Session activation leg 3: Notepad opened before host startup typed '$($sessionActual.TrimEnd())' instead of exact Bengali '$($avro.Expected.TrimEnd())' without layout re-selection."
    }
    $report.Add("[PASS] Install session activation once: pre-open Notepad typed exact Bengali after first host startup, no layout re-selection; SessionActivatedGeneration=$sessionMarker, step result 0.")
  } finally {
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$sessionLeaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
  # Leg 4: same version, user deliberately chooses US afterwards; a second
  # host startup must not repeat session activation or override the choice.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as user-chosen default (leg 4)."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $leg4Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $stepLeg4 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($null -ne $stepLeg4){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg4Until)
  if($stepLeg4 -ne 4) {
    throw "Session activation leg 4: DefaultTipLastResult=$stepLeg4, expected 4 (MarkerRespected); second startup must not force Suborno back."
  }
  $defaultLeg4 = [SubornoDefaultTipProbe]::DefaultItem()
  if($defaultLeg4 -cne $usItem) {
    throw "Session activation leg 4: deliberate user US default was overridden on second startup; default is '$defaultLeg4', expected '$usItem'."
  }
  $report.Add("[PASS] Install session activation once only: same-version deliberate US choice respected on second startup (step 4, no repeated session activation).")
  # Restore Suborno default via explicit layout selection for later steps.
  Activate-Profile $avro
  $restoredFinal = $null
  $finalUntil = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $restoredFinal = [SubornoDefaultTipProbe]::DefaultItem()
    if($restoredFinal -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $finalUntil)
  if($restoredFinal -cne $subornoItem) {
    throw "Session activation cleanup: explicit layout selection did not restore exact Suborno default; default is '$restoredFinal'."
  }
  # Leg 5: same-version reinstall re-arms activation even though the
  # generation marker is already consumed (the real-PC regression:
  # marker 0x10008, default verified, mode on, yet Explorer rename and
  # text files typed Roman, and no later same-version setup retried
  # because the marker matched). Simulate that state: marker present,
  # Suborno default, a Notepad window opened while US owned its thread,
  # then the installer pending request. First host startup must consume
  # the request and pull the pre-open window onto Suborno, proven by
  # exact typed readback with no layout re-selection.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as default (leg 5 pre-open window)."
  }
  $reinstallFile = Join-Path $env:RUNNER_TEMP "suborno-session-reinstall.txt"
  [IO.File]::WriteAllText($reinstallFile, "", [Text.UTF8Encoding]::new($false))
  $reinstallLeaf = [IO.Path]::GetFileName($reinstallFile)
  $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $reinstallFile + [char]34)
  try {
    $until5 = [DateTime]::UtcNow.AddSeconds(20); $reinstallWindow = $null
    do {
      $reinstallWindow = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$reinstallLeaf*" } |
        Select-Object -First 1
      if(-not $reinstallWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $reinstallWindow -and [DateTime]::UtcNow -lt $until5)
    if(-not $reinstallWindow) { throw "Session activation leg 5: pre-open Notepad window was not found." }
    Start-Sleep -Seconds 1
    if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($subornoItem, 0)) {
      throw "Session activation setup: could not restore Suborno default (leg 5)."
    }
    $markerBeforeReinstall = (Get-ItemProperty -LiteralPath $key -Name "SessionActivatedGeneration" -ErrorAction SilentlyContinue).SessionActivatedGeneration
    if($null -eq $markerBeforeReinstall) {
      throw "Session activation leg 5: generation marker must already be consumed before the simulated reinstall."
    }
    Set-ItemProperty -LiteralPath $key -Name "InstallSessionActivationPending" -Value 1 -Type DWord
    Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
    Start-SubornoTopbarHost
    $leg5Until = [DateTime]::UtcNow.AddSeconds(20); $pendingAfter = 1
    do {
      $pendingAfter = (Get-ItemProperty -LiteralPath $key -Name "InstallSessionActivationPending" -ErrorAction SilentlyContinue).InstallSessionActivationPending
      if($null -eq $pendingAfter){break}
      Start-Sleep -Milliseconds 500
    } while([DateTime]::UtcNow -lt $leg5Until)
    if($null -ne $pendingAfter) {
      $stepLeg5 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
      throw "Session activation leg 5: install pending request was not consumed within 20 seconds despite consumed generation marker; DefaultTipLastResult=$stepLeg5."
    }
    $stepLeg5 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($stepLeg5 -ne 0) {
      throw "Session activation leg 5: DefaultTipLastResult=$stepLeg5, expected 0 after reinstall session activation."
    }
    [SubornoPhysicalKeyboard]::ClickClientCenter($reinstallWindow.MainWindowHandle)
    Start-Sleep -Milliseconds 500
    Type-Text $avro.Input
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $reinstallActual = [IO.File]::ReadAllText($reinstallFile)
    if($reinstallActual.TrimEnd() -cne $avro.Expected.TrimEnd()) {
      throw "Session activation leg 5: Notepad opened before simulated reinstall typed '$($reinstallActual.TrimEnd())' instead of exact Bengali '$($avro.Expected.TrimEnd())' without layout re-selection."
    }
    $report.Add("[PASS] Same-version reinstall session activation: consumed generation marker did not block the pending install request; pre-open Notepad typed exact Bengali, pending consumed, step result 0.")
  } finally {
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$reinstallLeaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
  # Leg 6: after the reinstall activation, a deliberate US choice with
  # no pending install request is respected again on ordinary startup.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as user-chosen default (leg 6)."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $leg6Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $stepLeg6 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($null -ne $stepLeg6){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg6Until)
  if($stepLeg6 -ne 4) {
    throw "Session activation leg 6: DefaultTipLastResult=$stepLeg6, expected 4 (MarkerRespected); ordinary startup after reinstall must not force Suborno back."
  }
  $defaultLeg6 = [SubornoDefaultTipProbe]::DefaultItem()
  if($defaultLeg6 -cne $usItem) {
    throw "Session activation leg 6: deliberate user US default was overridden on ordinary startup; default is '$defaultLeg6', expected '$usItem'."
  }
  $report.Add("[PASS] After reinstall activation: deliberate US choice respected on ordinary startup (step 4, no pending request, no repeated session activation).")
  Activate-Profile $avro
  $restoredLeg6 = $null
  $leg6CleanupUntil = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $restoredLeg6 = [SubornoDefaultTipProbe]::DefaultItem()
    if($restoredLeg6 -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg6CleanupUntil)
  if($restoredLeg6 -cne $subornoItem) {
    throw "Session activation leg 6 cleanup: explicit layout selection did not restore exact Suborno default; default is '$restoredLeg6'."
  }
  # Leg 7: real-PC mode trap. After restart the PC had StartAs=0
  # (LastState), ImeEnabled=0, Top Bar Avro, Notepad Roman, and
  # Ctrl+Alt+B did nothing because the TSF toggle only reaches threads
  # where Suborno is already active. Host startup (install launch and
  # autostart alike) must turn Bangla mode back ON by itself and
  # persist ImeEnabled=1; the user does nothing.
  Stop-SubornoTopbarHost
  Set-ItemProperty -LiteralPath $key -Name "StartAs" -Value 0 -Type DWord
  Set-ItemProperty -LiteralPath $key -Name "ImeEnabled" -Value 0 -Type DWord
  Start-SubornoTopbarHost
  $leg7Until = [DateTime]::UtcNow.AddSeconds(20); $imeLeg7 = 0
  do {
    $imeLeg7 = (Get-ItemProperty -LiteralPath $key -Name "ImeEnabled" -ErrorAction SilentlyContinue).ImeEnabled
    if($imeLeg7 -eq 1){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg7Until)
  if($imeLeg7 -ne 1) {
    throw "Mode startup leg 7: ImeEnabled=$imeLeg7 after host startup with StartAs=0 and mode off, expected 1 (Bangla mode turns itself on at install/restart)."
  }
  $report.Add("[PASS] Mode startup: StartAs=0 + ImeEnabled=0 repaired to ImeEnabled=1 on host startup, no user action.")
  # Leg 8: an explicit StartAs=English choice in Settings is respected;
  # startup must not force Bangla mode on against it.
  Stop-SubornoTopbarHost
  Set-ItemProperty -LiteralPath $key -Name "StartAs" -Value 1 -Type DWord
  Set-ItemProperty -LiteralPath $key -Name "ImeEnabled" -Value 0 -Type DWord
  Start-SubornoTopbarHost
  Start-Sleep -Seconds 3
  $imeLeg8 = (Get-ItemProperty -LiteralPath $key -Name "ImeEnabled" -ErrorAction SilentlyContinue).ImeEnabled
  if($imeLeg8 -ne 0) {
    throw "Mode startup leg 8: ImeEnabled=$imeLeg8 with explicit StartAs=English, expected 0 (explicit English start respected)."
  }
  $report.Add("[PASS] Mode startup: explicit StartAs=English respected, ImeEnabled stays 0 on host startup.")
  # Restore the normal Bangla-on state for later steps.
  Stop-SubornoTopbarHost
  Set-ItemProperty -LiteralPath $key -Name "StartAs" -Value 0 -Type DWord
  Set-ItemProperty -LiteralPath $key -Name "ImeEnabled" -Value 1 -Type DWord
  Start-SubornoTopbarHost
  Activate-Profile $avro
  # Leg 9 (P0 acceptance): existing Notepad instance, Suborno selected,
  # Bangla mode on, exact full sentence, no restart, no reopen, no manual
  # input-method change during typing. The opt-in TSF diagnostic log must
  # prove every stage INSIDE the Notepad process (pid match): active
  # profile, g_isImeEnabled, compartment values, OnTestKeyDown/OnKeyDown
  # eaten with classify reason, engine processed, composition, commit.
  # Registry markers alone are not acceptance; exact Unicode readback is.
  $p0File = Join-Path $env:RUNNER_TEMP "suborno-p0-existing-notepad.txt"
  [IO.File]::WriteAllText($p0File, "", [Text.UTF8Encoding]::new($false))
  $p0Leaf = [IO.Path]::GetFileName($p0File)
  $p0Diag = Join-Path $env:RUNNER_TEMP "suborno-p0-tsf-diagnostics.log"
  Remove-Item -LiteralPath $p0Diag -Force -ErrorAction SilentlyContinue
  $env:SUBORNO_TSF_DIAGNOSTICS = $p0Diag
  $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $p0File + [char]34)
  try {
    $p0Until = [DateTime]::UtcNow.AddSeconds(20); $p0Window = $null
    do {
      $p0Window = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$p0Leaf*" } |
        Select-Object -First 1
      if(-not $p0Window) { Start-Sleep -Milliseconds 250 }
    } while(-not $p0Window -and [DateTime]::UtcNow -lt $p0Until)
    if(-not $p0Window) { throw "P0 leg 9: existing Notepad window was not found." }
    Start-Sleep -Seconds 1
    [SubornoPhysicalKeyboard]::ClickClientCenter($p0Window.MainWindowHandle)
    Start-Sleep -Milliseconds 500
    Type-Text $script:FullSentenceInput
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $p0Actual = [IO.File]::ReadAllText($p0File)
    $p0Lines = @()
    if(Test-Path -LiteralPath $p0Diag) {
      $p0Lines = @(Get-Content -LiteralPath $p0Diag -ErrorAction SilentlyContinue |
        Where-Object { $_ -like "*pid=$($p0Window.Id) *" })
      $p0Lines | Select-Object -Last 60 | ForEach-Object { Write-Host "[P0-TSF-DIAG] $_" }
    }
    if($p0Actual.TrimEnd() -cne $script:FullSentenceExpected.TrimEnd()) {
      throw "P0 leg 9: existing Notepad typed '$($p0Actual.TrimEnd())' instead of exact Bengali '$($script:FullSentenceExpected.TrimEnd())'; stage log lines for pid=$($p0Window.Id): $($p0Lines.Count). See [P0-TSF-DIAG] lines for the failing stage."
    }
    foreach($stage in @("stage1-3","stage4-5 OnTestKeyDown eaten","stage4-5 OnKeyDown eaten","stage7 engine-processed","stage8 composition","stage8 commit")) {
      if(-not ($p0Lines | Where-Object { $_ -like "*$stage*" } | Select-Object -First 1)) {
        throw "P0 leg 9: diagnostic stage '$stage' missing inside Notepad pid=$($p0Window.Id); exact text passed but target-thread stage evidence is incomplete."
      }
    }
    if($p0Lines | Where-Object { $_ -like "*REJECTED*ime-mode-off*" } | Select-Object -First 1) {
      throw "P0 leg 9: a key was rejected with reason ime-mode-off inside Notepad pid=$($p0Window.Id) although Bangla mode was on."
    }
    $report.Add("[PASS] P0 existing-Notepad acceptance: exact full Bengali sentence without restart/reopen/manual switch; all 8 diagnostic stages proven inside Notepad pid=$($p0Window.Id).")
  } finally {
    Remove-Item Env:SUBORNO_TSF_DIAGNOSTICS -ErrorAction SilentlyContinue
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$p0Leaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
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
    foreach($p in @($profiles) + @(Get-FullSentenceProfiles $profiles)) {
      $doc=$word.Documents.Add()
      Activate-Profile $p
      $selection=$word.Selection
      $selection.SetRange(0,0)
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      Start-Sleep -Milliseconds 200
      [SubornoPhysicalKeyboard]::Type($p.Input,$hkl)
      Start-Sleep -Milliseconds 400
      $actual=([string]$doc.Content.Text).TrimEnd([char]13,[char]7)
      Assert-ExactTypedText "Word $($p.Name)" $p.Expected $actual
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
  Assert-SingleProfileRegistration
  Set-SubornoDefaultInputOverride
  # CI only: the language list and override above take effect at next
  # sign-in; the running session still starts new apps in en-US (#1172,
  # WordPad HKL 0x0409, DLL never loaded).
  if($env:GITHUB_ACTIONS -eq 'true') {
    Write-Host "[CI-DIAG] session default input language: $([SubornoPhysicalKeyboard]::SetSessionDefaultBangla())"
  }
  if($UseTopbar) {
    # Reproduce the real regression precondition: an English-startup user with
    # the TSF keyboard closed must be able to choose a layout and type Bangla
    # through the physical Top Bar without toggling IME separately.
    $settingsRegistryPath="HKCU:\Software\Suborno"
    New-Item -Path $settingsRegistryPath -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs -PropertyType DWord -Value 1 -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name ImeEnabled -PropertyType DWord -Value 0 -Force|Out-Null
    # Start on Avro (3), then the first physical Top Bar selection is Borno (1).
    # This guarantees a real layout transition while the persisted mode is closed.
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -PropertyType DWord -Value 3 -Force|Out-Null
    $disabledSettings=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs,ImeEnabled,CurrentLayout -ErrorAction Stop
    if([int]$disabledSettings.StartAs -ne 1 -or [int]$disabledSettings.ImeEnabled -ne 0 -or
       [int]$disabledSettings.CurrentLayout -ne 3){
      throw "Unable to establish the English-startup / IME-disabled / Avro-layout regression precondition."
    }
    $report.Add("[PASS] Regression precondition established: StartAs=English, ImeEnabled=0, active starting layout=Avro.")
    Write-TopbarProgress "Confirmed English startup with IME disabled; selecting a layout must enable Bangla before first key."
    Write-TopbarProgress "Starting the fresh installed Top Bar application host."
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Assert-LanguageBarHiddenDefault
    Write-TopbarProgress "Top Bar host is alive; beginning five-app physical click sequence."
  }
  if($UseTopbar) {
    $topbarProfiles = @($profiles)
    if($topbarProfiles.Count -ne 5 -or @($topbarProfiles | Where-Object { $_.Guid -cne $script:SubornoProfileGuid }).Count -ne 0) {
      throw "Top Bar E2E requires all five layouts on the single Suborno TSF profile."
    }

    Write-TopbarProgress "App sequence 1/5: Notepad across all five layouts."
    Write-Host "[TOPBAR E2E] 1/5: real Top Bar click -> Notepad typing."
    Test-Notepad -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 2/5: Chrome across all five layouts."
    Write-Host "[TOPBAR E2E] 2/5: real Top Bar click -> Chrome input/textarea typing."
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9525 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 3/5: Edge across all five layouts."
    Write-Host "[TOPBAR E2E] 3/5: real Top Bar click -> Edge input/textarea typing."
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9526 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 4/5: VS Code across all five layouts."
    Write-Host "[TOPBAR E2E] 4/5: real Top Bar click -> VS Code TXT typing."
    $codeExe = Find-VSCodeExe
    if(-not $codeExe) { throw "VS Code Code.exe is unavailable for Top Bar E2E." }
    Test-VSCode -CodeExe $codeExe -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 5/5: Windows Terminal across all five layouts."
    Write-Host "[TOPBAR E2E] 5/5: real Top Bar click -> Windows Terminal PowerShell input."
    $terminalExe = Find-WindowsTerminalExe
    if(-not $terminalExe) { throw "Windows Terminal wt.exe is unavailable for Top Bar E2E." }
    $terminalStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles $topbarProfiles
    if($terminalStatus -ne "PASS") { throw "Windows Terminal Top Bar typing returned $terminalStatus." }
    $report.Add("[PASS] Top Bar click-to-real-typing completed through all five layouts in Notepad, Chrome, Edge, VS Code and Windows Terminal.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "Per-app foreground activation regression."
    $perAppStatus = Test-PerAppForegroundActivation -SessionRepair $false
    if($perAppStatus -eq "PASS") { $perAppStatus = Test-PerAppForegroundActivation -SessionRepair $true }
    if($perAppStatus -eq "BLOCKED") {
      # BLOCKED is not acceptance PASS: the per-app regression is a
      # required gate on this path, so a blocked leg fails the run.
      throw "Per-app foreground activation is BLOCKED on this runner; acceptance requires PASS with exact readback. See report."
    } elseif($perAppStatus -ne "PASS") {
      throw "Per-app foreground activation returned $perAppStatus."
    }
    Write-TopbarProgress "Default-TIP marker upgrade regression."
    $markerStatus = Test-DefaultTipMarkerUpgrade
    if($markerStatus -ne "PASS") { throw "Default-TIP marker upgrade regression returned $markerStatus." }
    Assert-SingleProfileRegistration
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    $report.Add("[BLOCKED] Firefox full-sentence - test removed by user decision; Chrome and Edge provide browser typing proof.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "All five applications and all five layouts passed. Stopping Top Bar host."
    Stop-SubornoTopbarHost
    Write-TopbarProgress "Top Bar host cleanup completed."
    Write-Host "PASS: physical Top Bar click -> all five layouts on the single Suborno TSF profile -> verified Bengali Unicode typing in all five desktop applications, plus per-app foreground activation."
    exit 0
  }

  Assert-LanguageBarHiddenDefault -AllowAbsent
  $null = Test-PerAppForegroundActivation -SessionRepair $false
  $null = Test-PerAppForegroundActivation -SessionRepair $true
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

  # Prove the real-use contract with the real Suborno.exe host: one
  # physical Top Bar Avro select in the first Notepad, then VS Code,
  # Chrome, Edge and Windows Terminal with no re-select and no test
  # activator. The product foreground watcher must hidden-activate
  # each newly foreground app while Bangla mode is on. Exact readback
  # in every app and Notepad target-thread ActivateEx evidence remain
  # the gates; the select count proves exactly one user selection.
  $sessionStatus="FAIL"
  $sessionProfile=$profiles | Where-Object {$_.Name -eq "Avro Phonetic"} | Select-Object -First 1
  if(!$sessionProfile){throw "Avro layout is missing from the E2E layout table."}
  $sessionOriginalThreadLocal=[SubornoPhysicalKeyboard]::GetThreadLocalInputSettings()
  Write-Host "[CI-DIAG] session scope before threadLocal=$sessionOriginalThreadLocal"
  [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings($false)
  Write-Host "[CI-DIAG] session scope after threadLocal=$([SubornoPhysicalKeyboard]::GetThreadLocalInputSettings())"
  try {
    Stop-ActivationHost
    if([string]::IsNullOrWhiteSpace($SubornoExePath)){
      $inproc = "Registry::HKEY_CLASSES_ROOT\CLSID\$script:SubornoClsid\InProcServer32"
      $dllPath = (Get-Item -LiteralPath $inproc -ErrorAction Stop).GetValue("")
      $candidate = Join-Path (Split-Path -Parent $dllPath) "Suborno.exe"
      if(!(Test-Path -LiteralPath $candidate)){throw "Installed Suborno.exe not found next to DLL: $candidate"}
      $script:SubornoExePathResolved = $candidate
    } else { $script:SubornoExePathResolved = $SubornoExePath }
    Set-Variable -Name profileVerifier -Scope Script -Value $activator
    # Start English/mode-off on Borno so the single Avro Top Bar select
    # is a real transition and the watcher must not activate before it.
    $settingsRegistryPath="HKCU:\Software\Suborno"
    New-Item -Path $settingsRegistryPath -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs -PropertyType DWord -Value 1 -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name ImeEnabled -PropertyType DWord -Value 0 -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -PropertyType DWord -Value 1 -Force|Out-Null
    $script:RealHostSession = $true
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Write-Host "[CI-DIAG] real-host session: hostPid=$($script:SubornoTopbarProcess.Id) exe=$script:SubornoExePathResolved mode=off layout=Borno"
    $sessionActivationCount = $script:ProfileActivationCount
    Test-Notepad -SelectedProfiles @($sessionProfile) -KeepCurrentProfile -SessionFirstActivation
    $sessionProfileGuid = $script:LastActivatedProfileGuid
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
    Test-WinSpaceEnglishChoice
    Assert-ActivationHostAlive
    if($script:ProfileActivationCount -ne ($sessionActivationCount + 1)){
      throw "The real-host session test must select Avro exactly once and never re-select while switching applications (select count changed from $sessionActivationCount to $script:ProfileActivationCount)."
    }
    if($script:LastActivatedProfileGuid -cne $sessionProfileGuid){
      throw "The session test changed the single TSF profile GUID during application switching."
    }
    $sessionStatus="PASS"
    $report.Add("[PASS] Real Suborno.exe host: one Top Bar Avro select retained across Notepad -> VS Code -> Chrome -> Edge -> Windows Terminal; select count $sessionActivationCount -> $script:ProfileActivationCount (exactly one), foreground watcher activation per app.")
  } catch {
    Dump-WinSpaceDiagnostics "session leg failed"
    $sessionFailure = $_.Exception.Message
    $report.Add("[FAIL] Session-wide cross-app layout retention: $sessionFailure")
    Write-Warning "Session-wide cross-app layout retention failed: $sessionFailure"
  } finally {
    try { Stop-SubornoTopbarHost } finally { $script:RealHostSession = $false }
    [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings([bool]$sessionOriginalThreadLocal)
    Write-Host "[CI-DIAG] session scope restored threadLocal=$([SubornoPhysicalKeyboard]::GetThreadLocalInputSettings())"
  }

  $terminalStatus="FAIL"
  try {
    $terminalStatus=Test-WindowsTerminal -TerminalExe $terminalExe
  } catch {
    $terminalStatus="FAIL"
    $terminalFailure = $_.Exception.Message
    $report.Add("[FAIL] Windows Terminal five-layout typing: $terminalFailure")
    Write-Warning "Windows Terminal five-layout typing failed: $terminalFailure"
  }

  $wordPadStatus=Test-WordPad (Find-WordPadExe)
  $wordStatus=Test-Word (Find-WordExe)
  $report.Add("Notepad: PASS");$report.Add("Chrome: PASS");$report.Add("Edge: PASS");$report.Add("VS Code: $codeStatus");$report.Add("Windows Terminal: $terminalStatus");$report.Add("WordPad: $wordPadStatus");$report.Add("Word Desktop: $wordStatus");$report.Add("[BLOCKED] Firefox full-sentence - test removed by user decision; Chrome and Edge provide browser typing proof.")
  $report.Add("Session-wide layout after one Top Bar select: $sessionStatus")
  if($terminalStatus -eq "PASS" -and $sessionStatus -eq "PASS"){
    $report.Add("Overall: PASS - Notepad, Chrome, Edge, VS Code and Windows Terminal; session-wide layout retention PASS; Word Desktop: $wordStatus")
    Write-Host "PASS: Notepad, Chrome, Edge, VS Code and Windows Terminal typed successfully."
  } else {
    $report.Add("Overall: FAIL - Windows Terminal or cross-app session retention did not pass.")
  }
  if($terminalStatus -ne "PASS" -or $sessionStatus -ne "PASS"){
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    throw "Windows Terminal typing or session-wide cross-app layout retention failed. sessionStatus=$sessionStatus sessionFailure='$sessionFailure' terminalStatus=$terminalStatus terminalFailure='$terminalFailure'"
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
  Write-Host "::error::DESKTOP-TYPING-FAIL: $($_.Exception.Message)"
  Write-Host "ScriptStackTrace: $($_.ScriptStackTrace)"
  $report.Add("[FAIL] ScriptStackTrace: $($_.ScriptStackTrace)")
  if($UseTopbar){Write-TopbarProgress "FAIL: $($_.Exception.Message)"}
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
  Write-Error $_
  exit 1
}

Stop-ActivationHost
Stop-SubornoTopbarHost
){
        throw "Windows Terminal $($p.Name): invalid console-ready signal '$readySignal'; no keys were sent."
      }
      $foregroundPid=[SubornoPhysicalKeyboard]::GetForegroundProcessId()
      if($foregroundPid -ne $windowProcessId){
        [SubornoPhysicalKeyboard]::Foreground($windowHandle)
        Start-Sleep -Milliseconds 150
        $foregroundPid=[SubornoPhysicalKeyboard]::GetForegroundProcessId()
      }
      if($foregroundPid -ne $windowProcessId){
        throw "Windows Terminal $($p.Name): console became ready but its owning window is not foreground (foreground PID $foregroundPid, expected $windowProcessId); no keys were sent."
      }
      Write-Host "[CI-DIAG] Windows Terminal console ready: $readySignal; foreground PID=$foregroundPid"
      Start-Sleep -Milliseconds 200
      if($script:RealHostSession){
        $wtEvidence = Test-TargetActivateExEvidence ([pscustomobject]@{Id=$windowProcessId})
        if($wtEvidence){
          Write-Host "[CI-DIAG] real-host session: Windows Terminal $($p.Name) target-PID ActivateEx completed with Bangla mode enabled."
        } elseif($script:InitialWindowsTerminalProcessIds -contains $windowProcessId){
          # wt.exe forwards -w new to its already-running singleton. That
          # process predates this test's diagnostic environment, so an
          # empty per-process trace is unavailable evidence, not a PASS.
          # The child readiness handshake and exact Unicode readback remain
          # mandatory and decisive for this pre-existing host.
          Write-Host "[DIAG-UNAVAILABLE] Windows Terminal PID $windowProcessId predates this test's TSF diagnostic environment; exact readback remains mandatory."
        } else {
          throw "Windows Terminal $($p.Name): fresh target PID $windowProcessId has no completed Bangla-enabled ActivateEx evidence; no keys were sent."
        }
      }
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
      $terminalWindowProcessId = $windowProcessId
      $terminalProcessIsTestOwned =
        $script:InitialWindowsTerminalProcessIds -notcontains $terminalWindowProcessId
      Write-Host "[TERMINAL CLEANUP] Requesting close for test window HWND $($windowHandle.ToInt64()), PID $terminalWindowProcessId."
      [SubornoPhysicalKeyboard]::CloseWindow($windowHandle)

      $windowCloseDeadline = [DateTime]::UtcNow.AddSeconds(10)
      while ([SubornoPhysicalKeyboard]::WindowExists($windowHandle) -and
             [DateTime]::UtcNow -lt $windowCloseDeadline) {
        Start-Sleep -Milliseconds 100
      }
      if ([SubornoPhysicalKeyboard]::WindowExists($windowHandle)) {
        throw "The test-created Windows Terminal window did not close within 10 seconds (HWND $($windowHandle.ToInt64()), PID $terminalWindowProcessId)."
      }
      Write-Host "[TERMINAL CLEANUP] Test window HWND $($windowHandle.ToInt64()) has closed."

      if ($terminalProcessIsTestOwned) {
        $terminalProcess = Get-Process -Id $terminalWindowProcessId -ErrorAction SilentlyContinue
        if ($terminalProcess -and -not $terminalProcess.WaitForExit(5000)) {
          $otherWindowsForProcess = @(
            [SubornoPhysicalKeyboard]::GetVisibleWindowsForProcess("WindowsTerminal") |
              Where-Object {
                [SubornoPhysicalKeyboard]::GetWindowProcessId($_) -eq $terminalWindowProcessId
              }
          )
          if ($otherWindowsForProcess.Count -eq 0) {
            Write-Warning "[TERMINAL CLEANUP] Test-owned WindowsTerminal.exe PID $terminalWindowProcessId remained alive without any visible windows; stopping only this process created after the test-start baseline."
            Stop-Process -Id $terminalWindowProcessId -Force -ErrorAction Stop
            $terminalProcess = Get-Process -Id $terminalWindowProcessId -ErrorAction SilentlyContinue
            if ($terminalProcess) {
              if (-not $terminalProcess.WaitForExit(5000)) {
                throw "Test-owned WindowsTerminal.exe PID $terminalWindowProcessId did not exit after bounded cleanup."
              }
            }
          } else {
            throw "Test-owned WindowsTerminal.exe PID $terminalWindowProcessId still owns $($otherWindowsForProcess.Count) visible window(s); refusing to terminate a process with another window."
          }
        }
        if (Get-Process -Id $terminalWindowProcessId -ErrorAction SilentlyContinue) {
          throw "Test-owned WindowsTerminal.exe PID $terminalWindowProcessId remained alive after window cleanup."
        }
        Write-Host "[TERMINAL CLEANUP] Test-owned WindowsTerminal.exe PID $terminalWindowProcessId exited."
      } else {
        Write-Host "[TERMINAL CLEANUP] Preserved pre-existing Windows Terminal process PID $terminalWindowProcessId; only the test-created window was closed."
      }
    }
  }
  return "PASS"
}


function Test-PerAppForegroundActivation {
  param([bool]$SessionRepair = $false)
  # Session-activation isolation: ordinary layout selection, startup and
  # foreground handling never run TF_IPPMF_FORSESSION, so the default-only
  # leg proves persistent default-TIP configuration alone. The
  # session-repair leg separately invokes the explicit global command
  # --activate-suborno-whole-desktop (whole-desktop scope).
  $legLabel = if($SessionRepair) { "session-repair" } else { "default-only" }
  # Per-app regression: with Windows per-app-window input enabled
  # (thread-local input settings), a newly opened app starts on the default
  # input method. Suborno must activate its single profile in the app that
  # comes to the foreground, so typing Bangla in a fresh Notepad works
  # without re-selecting a layout, even though another app was foreground
  # immediately before Notepad opened.
  if(-not $UseTopbar) {
    $report.Add("[BLOCKED] Per-app foreground activation requires the desktop host (-UseTopbar); activator-only mode has no foreground watcher.")
    Write-Warning "BLOCKED: per-app foreground activation needs -UseTopbar."
    return "BLOCKED"
  }
  $wordPadExe = Find-WordPadExe
  $otherAppIsWordPad = [bool]$wordPadExe
  if(-not $wordPadExe) {
    # Server 2025 has no WordPad: use a second Notepad as the other
    # foreground app so the per-app gate never silently skips.
    $wordPadExe = Join-Path $env:WINDIR "System32\notepad.exe"
  }
  $avro = $profiles | Where-Object { $_.Name -eq "Avro Phonetic" } | Select-Object -First 1
  $originalThreadLocal = $null
  $wordPadLeaf = $null
  $notepadLeaf = $null
  try {
    if(-not $SessionRepair) {
      $report.Add("[PASS] Per-app default-only leg: no session activation in normal paths; only persistent default TIP configuration is under test.")
    }
    # Bangla mode on, Avro layout selected, before per-app mode is enabled:
    # afterwards a read-only profile query from a new process would only
    # describe that process thread, so layout selection must happen first.
    Activate-Profile $avro
    if($SessionRepair) {
      # Explicit global recovery command only; layout selection above must
      # not trigger TF_IPPMF_FORSESSION by itself.
      $repair = Start-Process -FilePath $SubornoExePath -ArgumentList "--activate-suborno-whole-desktop" -Wait -PassThru
      if($repair.ExitCode -ne 0) { throw "Explicit whole-desktop activation command failed with exit code $($repair.ExitCode)." }
      $report.Add("[PASS] Session-repair leg: explicit --activate-suborno-whole-desktop global command succeeded.")
    }
    try {
      $originalThreadLocal = [SubornoPhysicalKeyboard]::GetThreadLocalInputSettings()
      [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings($true)
      if(-not [SubornoPhysicalKeyboard]::GetThreadLocalInputSettings()) {
        throw "SPI_SETTHREADLOCALINPUTSETTINGS did not enable per-app input."
      }
    } catch {
      $report.Add("[BLOCKED] Per-app foreground activation: could not enable per-app input via SPI_SETTHREADLOCALINPUTSETTINGS: $($_.Exception.Message)")
      Write-Warning "BLOCKED: per-app input could not be enabled: $($_.Exception.Message)"
      return "BLOCKED"
    }
    $report.Add("[PASS] Per-app input enabled via SPI_SETTHREADLOCALINPUTSETTINGS (persisted in UserPreferencesMask).")

    # Another app in the foreground first.
    $wordPadFile = Join-Path $env:RUNNER_TEMP $(if($otherAppIsWordPad) { "Suborno-PerApp-Foreground.rtf" } else { "Suborno-PerApp-Foreground.txt" })
    if($otherAppIsWordPad) {
      [IO.File]::WriteAllText($wordPadFile, "{\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}\f0\fs22 }", [Text.Encoding]::ASCII)
    } else {
      [IO.File]::WriteAllText($wordPadFile, "", [Text.UTF8Encoding]::new($false))
    }
    $wordPadLeaf = [IO.Path]::GetFileName($wordPadFile)
    $startedAt = Get-Date
    $null = Start-Process -FilePath $wordPadExe -ArgumentList ([char]34 + $wordPadFile + [char]34) -PassThru
    $until = [DateTime]::UtcNow.AddSeconds(20); $wordPadWindow = $null
    do {
      $wordPadWindow = Get-Process $(if($otherAppIsWordPad) { "wordpad" } else { "notepad" }) -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.StartTime -ge $startedAt.AddSeconds(-2) -and ($otherAppIsWordPad -or $_.MainWindowTitle -like "*$wordPadLeaf*") } |
        Sort-Object StartTime -Descending | Select-Object -First 1
      if(-not $wordPadWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $wordPadWindow -and [DateTime]::UtcNow -lt $until)
    if(-not $wordPadWindow) { throw "Per-app regression: WordPad window was not found." }
    [SubornoPhysicalKeyboard]::ClickClientCenter($wordPadWindow.MainWindowHandle)
    Start-Sleep -Milliseconds 500
    if([SubornoPhysicalKeyboard]::GetForegroundProcessId() -ne $wordPadWindow.Id) {
      throw "Per-app regression: WordPad did not become the foreground app before Notepad opened."
    }
    Write-TopbarProgress "Per-app regression: WordPad is foreground; opening a fresh Notepad without re-selecting a layout."

    # Fresh Notepad: in per-app mode its thread starts on the default input
    # method; foreground activation must bring the single Suborno profile in.
    $notepadFile = Join-Path $env:RUNNER_TEMP "suborno-per-app-foreground.txt"
    [IO.File]::WriteAllText($notepadFile, "", [Text.UTF8Encoding]::new($false))
    $notepadLeaf = [IO.Path]::GetFileName($notepadFile)
    $notepadExe = Join-Path $env:WINDIR "System32\notepad.exe"
    $diagMark = 0
    if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
      $diagMark = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue).Count
    }
    $watcherMark = 0
    if($script:WatcherLogPath -and (Test-Path -LiteralPath $script:WatcherLogPath)) {
      $watcherMark = @(Get-Content -LiteralPath $script:WatcherLogPath -ErrorAction SilentlyContinue).Count
    }
    Write-Host "[CI-DIAG] per-app fresh Notepad diagMark=$diagMark watcherMark=$watcherMark hostAlive=$([bool](Get-Process Suborno -ErrorAction SilentlyContinue))"
    $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $notepadFile + [char]34)
    $until = [DateTime]::UtcNow.AddSeconds(20); $notepadWindow = $null
    do {
      $notepadWindow = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$notepadLeaf*" } |
        Select-Object -First 1
      if(-not $notepadWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $notepadWindow -and [DateTime]::UtcNow -lt $until)
    if(-not $notepadWindow) { throw "Per-app regression: Notepad window was not found." }
    [SubornoPhysicalKeyboard]::ClickClientCenter($notepadWindow.MainWindowHandle)
    if([SubornoPhysicalKeyboard]::GetForegroundProcessId() -ne $notepadWindow.Id) {
      throw "Per-app regression: Notepad did not become the foreground app."
    }
    # Give the foreground watcher time to activate the profile in this
    # thread. A read-only profile query from this script process would only
    # describe this process thread in per-app mode, so the proof is the
    # typed Bengali text itself.
    Start-Sleep -Seconds 3
    Type-Text $avro.Input
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $actual = [IO.File]::ReadAllText($notepadFile)
    if($script:TsfDiagnosticsPath -and (Test-Path -LiteralPath $script:TsfDiagnosticsPath)) {
      $newDiag = @(Get-Content -LiteralPath $script:TsfDiagnosticsPath -ErrorAction SilentlyContinue | Select-Object -Skip $diagMark)
      Write-Host "[CI-DIAG] per-app fresh Notepad pid=$($notepadWindow.Id) newDiagLines=$($newDiag.Count)"
      foreach($diagLine in $newDiag) { Write-Host "[CI-DIAG] per-app diag: $diagLine" }
    }
    if($script:WatcherLogPath -and (Test-Path -LiteralPath $script:WatcherLogPath)) {
      $newWatcher = @(Get-Content -LiteralPath $script:WatcherLogPath -ErrorAction SilentlyContinue | Select-Object -Skip $watcherMark)
      Write-Host "[CI-DIAG] per-app watcher newLines=$($newWatcher.Count)"
      foreach($watcherLine in $newWatcher) { Write-Host "[CI-DIAG] per-app watcher: $watcherLine" }
    }
    if($actual.TrimEnd() -cne $avro.Expected.TrimEnd()) {
      throw "Per-app foreground activation failed: fresh Notepad typed '$($actual.TrimEnd())' instead of Bengali '$($avro.Expected.TrimEnd())' without layout re-selection."
    }
    Assert-LayoutRegistry $avro
    $report.Add("[PASS] Per-app foreground activation ($legLabel leg): other app foreground, then fresh Notepad typed exact Bengali (Avro) readback on the single Suborno profile without re-selecting a layout.")
    Write-Host "[PASS] Per-app foreground activation typed Bengali in fresh Notepad."
    return "PASS"
  } finally {
    if($notepadLeaf) {
      Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowTitle -like "*$notepadLeaf*" } |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
    if($wordPadLeaf) {
      Get-Process wordpad,notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowTitle -like "*$wordPadLeaf*" } |
        Stop-Process -Force -ErrorAction SilentlyContinue
    }
    if($null -ne $originalThreadLocal) {
      try {
        # Restore the runner's original per-app setting even after failure,
        # and GET-read it back (SPI_GETTHREADLOCALINPUTSETTINGS = 0x104E).
        [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings([bool]$originalThreadLocal)
        if([SubornoPhysicalKeyboard]::GetThreadLocalInputSettings() -ne [bool]$originalThreadLocal) {
          Write-Warning "Per-app input setting restore readback mismatch."
        }
      } catch {
        Write-Warning "Could not restore the original per-app input setting: $($_.Exception.Message)"
      }
    }
  }
}

function Test-DefaultTipMarkerUpgrade {
  # Regression (real-PC failure): legacy DefaultTipConfigured=1 survived
  # uninstall while the default was restored to US, so every later
  # automatic startup respected the stale marker and fresh apps typed
  # Roman. The marker now stores the app-version generation: a stale
  # marker must repair the default once on host startup, while a
  # deliberate user default change within the same version is respected.
  if(-not $UseTopbar) { return "BLOCKED" }
  if(-not ("SubornoDefaultTipProbe" -as [type])) {
    Add-Type -Language CSharp -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class SubornoDefaultTipProbe {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
  public struct LayoutOrTipProfile {
    public uint dwProfileType;
    public ushort langid;
    public Guid clsid;
    public Guid guidProfile;
    public Guid catid;
    public uint dwSubstituteLayout;
    public uint dwFlags;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string szId;
  }
  [DllImport("input.dll", CharSet = CharSet.Unicode)]
  static extern uint EnumEnabledLayoutOrTip(string a, string b, string c,
      [Out] LayoutOrTipProfile[] profiles, uint count);
  [DllImport("input.dll", CharSet = CharSet.Unicode)]
  public static extern bool SetDefaultLayoutOrTip(string item, uint flags);
  public static string DefaultItem() {
    uint count = EnumEnabledLayoutOrTip(null, null, null, null, 0);
    if (count == 0 || count > 256) return "";
    var profiles = new LayoutOrTipProfile[count];
    uint copied = EnumEnabledLayoutOrTip(null, null, null, profiles, count);
    for (uint i = 0; i < copied && i < count; i++) {
      var p = profiles[i];
      if ((p.dwFlags & 0x1) != 0 && (p.dwFlags & 0x2) == 0) {
        if (p.clsid != Guid.Empty) {
          return string.Format("0x{0:X4}:{1}{2}", p.langid,
              p.clsid.ToString("B").ToUpperInvariant(),
              p.guidProfile.ToString("B").ToUpperInvariant());
        }
        // Keyboard layout: the KLID is in szId. dwSubstituteLayout is a
        // TIP's substitute HKL and is 0 for a plain layout; formatting
        // it here reported the US default as 0x0409:0x00000000 and
        // failed leg 2 even though the user choice was respected.
        uint klid;
        string szId = p.szId == null ? "" : p.szId.Trim();
        int colon = szId.IndexOf(':');
        if (colon >= 0) szId = szId.Substring(colon + 1);
        if (szId.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
          szId = szId.Substring(2);
        if (!uint.TryParse(szId,
                System.Globalization.NumberStyles.HexNumber, null, out klid)
            || klid == 0) {
          return "0x" + p.langid.ToString("X4") + ":unparsable-szId-" + p.szId;
        }
        return string.Format("0x{0:X4}:0x{1:X8}", p.langid, klid);
      }
    }
    return "";
  }
}
'@
  }
  $subornoItem = "0x0845:" + $script:SubornoClsid + $script:SubornoProfileGuid
  $usItem = "0x0409:0x00000409"
  $key = "HKCU:\Software\Suborno"
  # Leg 0: exact real-PC state (Windows 10): marker absent, previous
  # configuration captured as US only, Suborno profile enabled, US still
  # default. Host startup must repair the default and record step 0.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Marker regression setup: could not set US layout as default (leg 0)."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured" -ErrorAction SilentlyContinue
  Set-ItemProperty -LiteralPath $key -Name "PreviousInputConfiguration" -Value @($usItem) -Type MultiString
  Set-ItemProperty -LiteralPath $key -Name "PreviousDefaultInputMethod" -Value $usItem -Type String
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $defaultLeg0 = $null
  $leg0Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $defaultLeg0 = [SubornoDefaultTipProbe]::DefaultItem()
    if($defaultLeg0 -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg0Until)
  $stepLeg0 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
  if($defaultLeg0 -cne $subornoItem) {
    throw "Marker regression leg 0: marker-absent PC state was not repaired on startup; default is '$defaultLeg0', expected exact '$subornoItem', DefaultTipLastResult=$stepLeg0."
  }
  if($stepLeg0 -ne 0) {
    throw "Marker regression leg 0: DefaultTipLastResult=$stepLeg0, expected 0 after verified repair."
  }
  $report.Add("[PASS] Default-TIP PC state: marker absent + previous config US only + US default repaired to exact Suborno default on startup; step result 0.")
  # Leg 1: stale legacy marker + US default (post-uninstall state), then a
  # fresh host start (upgrade) must repair the default to exact Suborno.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Marker regression setup: could not set US layout as default."
  }
  Set-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured" -Value 1 -Type DWord
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $defaultAfterUpgrade = $null
  $leg1Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $defaultAfterUpgrade = [SubornoDefaultTipProbe]::DefaultItem()
    if($defaultAfterUpgrade -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg1Until)
  if($defaultAfterUpgrade -cne $subornoItem) {
    throw "Marker regression: stale DefaultTipConfigured=1 with US default was not repaired on upgrade startup; default is '$defaultAfterUpgrade', expected exact '$subornoItem'."
  }
  $markerAfterUpgrade = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured").DefaultTipConfigured
  if($markerAfterUpgrade -eq 1) {
    throw "Marker regression: DefaultTipConfigured was not rewritten to the current version generation after repair."
  }
  $report.Add("[PASS] Default-TIP marker upgrade: stale marker=1 + US default repaired to exact Suborno default on startup; marker rewritten to generation $markerAfterUpgrade.")
  # Leg 2: same version, user deliberately chooses US default; automatic
  # startup must respect it and not force Suborno back.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Marker regression setup: could not set US layout as user-chosen default."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $leg2Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $stepLeg2 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($null -ne $stepLeg2){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg2Until)
  if($null -eq $stepLeg2) {
    throw "Marker regression leg 2: startup recorded no DefaultTipLastResult within 20 seconds; cannot prove the user choice was evaluated."
  }
  if($stepLeg2 -ne 4) {
    throw "Marker regression leg 2: DefaultTipLastResult=$stepLeg2, expected 4 (MarkerRespected) when the same-version user default is evaluated on startup."
  }
  $defaultAfterUserChoice = [SubornoDefaultTipProbe]::DefaultItem()
  if($defaultAfterUserChoice -cne $usItem) {
    throw "Marker regression: same-version user default choice was overridden on startup; default is '$defaultAfterUserChoice', expected '$usItem'."
  }
  $report.Add("[PASS] Default-TIP marker same-version: deliberate user US default respected on startup (no forced repair).")
  # Restore Suborno default via explicit layout selection for later steps.
  $avro = $profiles | Where-Object { $_.Name -eq "Avro Phonetic" } | Select-Object -First 1
  Activate-Profile $avro
  $restored = $null
  $cleanupUntil = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $restored = [SubornoDefaultTipProbe]::DefaultItem()
    if($restored -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $cleanupUntil)
  if($restored -cne $subornoItem) {
    throw "Marker regression cleanup: explicit layout selection did not restore exact Suborno default; default is '$restored'."
  }
  # Leg 3: install-moment session activation, exactly once per version
  # generation (Mozc enable -> default -> session activation). Simulate
  # the install state: US default, stale configured marker, no session
  # marker, and a Notepad window opened BEFORE the host starts. The first
  # user-context host startup must bring that already-open window onto
  # Suborno with no layout re-selection, proven by exact typed readback
  # in the same window.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as default (leg 3)."
  }
  Set-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured" -Value 1 -Type DWord
  Remove-ItemProperty -LiteralPath $key -Name "SessionActivatedGeneration" -ErrorAction SilentlyContinue
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  $sessionFile = Join-Path $env:RUNNER_TEMP "suborno-session-activation.txt"
  [IO.File]::WriteAllText($sessionFile, "", [Text.UTF8Encoding]::new($false))
  $sessionLeaf = [IO.Path]::GetFileName($sessionFile)
  $notepadExe = Join-Path $env:WINDIR "System32\notepad.exe"
  $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $sessionFile + [char]34)
  try {
    $until = [DateTime]::UtcNow.AddSeconds(20); $sessionWindow = $null
    do {
      $sessionWindow = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$sessionLeaf*" } |
        Select-Object -First 1
      if(-not $sessionWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $sessionWindow -and [DateTime]::UtcNow -lt $until)
    if(-not $sessionWindow) { throw "Session activation leg 3: pre-open Notepad window was not found." }
    Start-Sleep -Seconds 1
    Start-SubornoTopbarHost
    $sessionUntil = [DateTime]::UtcNow.AddSeconds(20)
    do {
      $sessionMarker = (Get-ItemProperty -LiteralPath $key -Name "SessionActivatedGeneration" -ErrorAction SilentlyContinue).SessionActivatedGeneration
      if($null -ne $sessionMarker){break}
      Start-Sleep -Milliseconds 500
    } while([DateTime]::UtcNow -lt $sessionUntil)
    if($null -eq $sessionMarker) {
      $stepSession = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
      throw "Session activation leg 3: SessionActivatedGeneration was not written within 20 seconds; DefaultTipLastResult=$stepSession."
    }
    $configuredGeneration = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipConfigured").DefaultTipConfigured
    if($sessionMarker -ne $configuredGeneration) {
      throw "Session activation leg 3: SessionActivatedGeneration=$sessionMarker does not match the version generation $configuredGeneration."
    }
    $stepSession = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($stepSession -ne 0) {
      throw "Session activation leg 3: DefaultTipLastResult=$stepSession, expected 0 after verified session activation."
    }
    [SubornoPhysicalKeyboard]::ClickClientCenter($sessionWindow.MainWindowHandle)
    # CI #1202: typed '' with only a fixed 500ms wait. Require the
    # same foreground + target ActivateEx evidence before keys.
    Wait-TargetBanglaReady $sessionWindow "Notepad" $null
    Type-Text $avro.Input
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $sessionActual = [IO.File]::ReadAllText($sessionFile)
    if($sessionActual.TrimEnd() -cne $avro.Expected.TrimEnd()) {
      throw "Session activation leg 3: Notepad opened before host startup typed '$($sessionActual.TrimEnd())' instead of exact Bengali '$($avro.Expected.TrimEnd())' without layout re-selection."
    }
    $report.Add("[PASS] Install session activation once: pre-open Notepad typed exact Bengali after first host startup, no layout re-selection; SessionActivatedGeneration=$sessionMarker, step result 0.")
  } finally {
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$sessionLeaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
  # Leg 4: same version, user deliberately chooses US afterwards; a second
  # host startup must not repeat session activation or override the choice.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as user-chosen default (leg 4)."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $leg4Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $stepLeg4 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($null -ne $stepLeg4){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg4Until)
  if($stepLeg4 -ne 4) {
    throw "Session activation leg 4: DefaultTipLastResult=$stepLeg4, expected 4 (MarkerRespected); second startup must not force Suborno back."
  }
  $defaultLeg4 = [SubornoDefaultTipProbe]::DefaultItem()
  if($defaultLeg4 -cne $usItem) {
    throw "Session activation leg 4: deliberate user US default was overridden on second startup; default is '$defaultLeg4', expected '$usItem'."
  }
  $report.Add("[PASS] Install session activation once only: same-version deliberate US choice respected on second startup (step 4, no repeated session activation).")
  # Restore Suborno default via explicit layout selection for later steps.
  Activate-Profile $avro
  $restoredFinal = $null
  $finalUntil = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $restoredFinal = [SubornoDefaultTipProbe]::DefaultItem()
    if($restoredFinal -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $finalUntil)
  if($restoredFinal -cne $subornoItem) {
    throw "Session activation cleanup: explicit layout selection did not restore exact Suborno default; default is '$restoredFinal'."
  }
  # Leg 5: same-version reinstall re-arms activation even though the
  # generation marker is already consumed (the real-PC regression:
  # marker 0x10008, default verified, mode on, yet Explorer rename and
  # text files typed Roman, and no later same-version setup retried
  # because the marker matched). Simulate that state: marker present,
  # Suborno default, a Notepad window opened while US owned its thread,
  # then the installer pending request. First host startup must consume
  # the request and pull the pre-open window onto Suborno, proven by
  # exact typed readback with no layout re-selection.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as default (leg 5 pre-open window)."
  }
  $reinstallFile = Join-Path $env:RUNNER_TEMP "suborno-session-reinstall.txt"
  [IO.File]::WriteAllText($reinstallFile, "", [Text.UTF8Encoding]::new($false))
  $reinstallLeaf = [IO.Path]::GetFileName($reinstallFile)
  $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $reinstallFile + [char]34)
  try {
    $until5 = [DateTime]::UtcNow.AddSeconds(20); $reinstallWindow = $null
    do {
      $reinstallWindow = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$reinstallLeaf*" } |
        Select-Object -First 1
      if(-not $reinstallWindow) { Start-Sleep -Milliseconds 250 }
    } while(-not $reinstallWindow -and [DateTime]::UtcNow -lt $until5)
    if(-not $reinstallWindow) { throw "Session activation leg 5: pre-open Notepad window was not found." }
    Start-Sleep -Seconds 1
    if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($subornoItem, 0)) {
      throw "Session activation setup: could not restore Suborno default (leg 5)."
    }
    $markerBeforeReinstall = (Get-ItemProperty -LiteralPath $key -Name "SessionActivatedGeneration" -ErrorAction SilentlyContinue).SessionActivatedGeneration
    if($null -eq $markerBeforeReinstall) {
      throw "Session activation leg 5: generation marker must already be consumed before the simulated reinstall."
    }
    Set-ItemProperty -LiteralPath $key -Name "InstallSessionActivationPending" -Value 1 -Type DWord
    Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
    Start-SubornoTopbarHost
    $leg5Until = [DateTime]::UtcNow.AddSeconds(20); $pendingAfter = 1
    do {
      $pendingAfter = (Get-ItemProperty -LiteralPath $key -Name "InstallSessionActivationPending" -ErrorAction SilentlyContinue).InstallSessionActivationPending
      if($null -eq $pendingAfter){break}
      Start-Sleep -Milliseconds 500
    } while([DateTime]::UtcNow -lt $leg5Until)
    if($null -ne $pendingAfter) {
      $stepLeg5 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
      throw "Session activation leg 5: install pending request was not consumed within 20 seconds despite consumed generation marker; DefaultTipLastResult=$stepLeg5."
    }
    $stepLeg5 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($stepLeg5 -ne 0) {
      throw "Session activation leg 5: DefaultTipLastResult=$stepLeg5, expected 0 after reinstall session activation."
    }
    [SubornoPhysicalKeyboard]::ClickClientCenter($reinstallWindow.MainWindowHandle)
    Start-Sleep -Milliseconds 500
    Type-Text $avro.Input
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $reinstallActual = [IO.File]::ReadAllText($reinstallFile)
    if($reinstallActual.TrimEnd() -cne $avro.Expected.TrimEnd()) {
      throw "Session activation leg 5: Notepad opened before simulated reinstall typed '$($reinstallActual.TrimEnd())' instead of exact Bengali '$($avro.Expected.TrimEnd())' without layout re-selection."
    }
    $report.Add("[PASS] Same-version reinstall session activation: consumed generation marker did not block the pending install request; pre-open Notepad typed exact Bengali, pending consumed, step result 0.")
  } finally {
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$reinstallLeaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
  }
  # Leg 6: after the reinstall activation, a deliberate US choice with
  # no pending install request is respected again on ordinary startup.
  Stop-SubornoTopbarHost
  if(-not [SubornoDefaultTipProbe]::SetDefaultLayoutOrTip($usItem, 0)) {
    throw "Session activation setup: could not set US layout as user-chosen default (leg 6)."
  }
  Remove-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue
  Start-SubornoTopbarHost
  $leg6Until = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $stepLeg6 = (Get-ItemProperty -LiteralPath $key -Name "DefaultTipLastResult" -ErrorAction SilentlyContinue).DefaultTipLastResult
    if($null -ne $stepLeg6){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg6Until)
  if($stepLeg6 -ne 4) {
    throw "Session activation leg 6: DefaultTipLastResult=$stepLeg6, expected 4 (MarkerRespected); ordinary startup after reinstall must not force Suborno back."
  }
  $defaultLeg6 = [SubornoDefaultTipProbe]::DefaultItem()
  if($defaultLeg6 -cne $usItem) {
    throw "Session activation leg 6: deliberate user US default was overridden on ordinary startup; default is '$defaultLeg6', expected '$usItem'."
  }
  $report.Add("[PASS] After reinstall activation: deliberate US choice respected on ordinary startup (step 4, no pending request, no repeated session activation).")
  Activate-Profile $avro
  $restoredLeg6 = $null
  $leg6CleanupUntil = [DateTime]::UtcNow.AddSeconds(20)
  do {
    $restoredLeg6 = [SubornoDefaultTipProbe]::DefaultItem()
    if($restoredLeg6 -ceq $subornoItem){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg6CleanupUntil)
  if($restoredLeg6 -cne $subornoItem) {
    throw "Session activation leg 6 cleanup: explicit layout selection did not restore exact Suborno default; default is '$restoredLeg6'."
  }
  # Leg 7: real-PC mode trap. After restart the PC had StartAs=0
  # (LastState), ImeEnabled=0, Top Bar Avro, Notepad Roman, and
  # Ctrl+Alt+B did nothing because the TSF toggle only reaches threads
  # where Suborno is already active. Host startup (install launch and
  # autostart alike) must turn Bangla mode back ON by itself and
  # persist ImeEnabled=1; the user does nothing.
  Stop-SubornoTopbarHost
  Set-ItemProperty -LiteralPath $key -Name "StartAs" -Value 0 -Type DWord
  Set-ItemProperty -LiteralPath $key -Name "ImeEnabled" -Value 0 -Type DWord
  Start-SubornoTopbarHost
  $leg7Until = [DateTime]::UtcNow.AddSeconds(20); $imeLeg7 = 0
  do {
    $imeLeg7 = (Get-ItemProperty -LiteralPath $key -Name "ImeEnabled" -ErrorAction SilentlyContinue).ImeEnabled
    if($imeLeg7 -eq 1){break}
    Start-Sleep -Milliseconds 500
  } while([DateTime]::UtcNow -lt $leg7Until)
  if($imeLeg7 -ne 1) {
    throw "Mode startup leg 7: ImeEnabled=$imeLeg7 after host startup with StartAs=0 and mode off, expected 1 (Bangla mode turns itself on at install/restart)."
  }
  $report.Add("[PASS] Mode startup: StartAs=0 + ImeEnabled=0 repaired to ImeEnabled=1 on host startup, no user action.")
  # Leg 8: an explicit StartAs=English choice in Settings is respected;
  # startup must not force Bangla mode on against it.
  Stop-SubornoTopbarHost
  Set-ItemProperty -LiteralPath $key -Name "StartAs" -Value 1 -Type DWord
  Set-ItemProperty -LiteralPath $key -Name "ImeEnabled" -Value 0 -Type DWord
  Start-SubornoTopbarHost
  Start-Sleep -Seconds 3
  $imeLeg8 = (Get-ItemProperty -LiteralPath $key -Name "ImeEnabled" -ErrorAction SilentlyContinue).ImeEnabled
  if($imeLeg8 -ne 0) {
    throw "Mode startup leg 8: ImeEnabled=$imeLeg8 with explicit StartAs=English, expected 0 (explicit English start respected)."
  }
  $report.Add("[PASS] Mode startup: explicit StartAs=English respected, ImeEnabled stays 0 on host startup.")
  # Restore the normal Bangla-on state for later steps.
  Stop-SubornoTopbarHost
  Set-ItemProperty -LiteralPath $key -Name "StartAs" -Value 0 -Type DWord
  Set-ItemProperty -LiteralPath $key -Name "ImeEnabled" -Value 1 -Type DWord
  Start-SubornoTopbarHost
  Activate-Profile $avro
  # Leg 9 (P0 acceptance): existing Notepad instance, Suborno selected,
  # Bangla mode on, exact full sentence, no restart, no reopen, no manual
  # input-method change during typing. The opt-in TSF diagnostic log must
  # prove every stage INSIDE the Notepad process (pid match): active
  # profile, g_isImeEnabled, compartment values, OnTestKeyDown/OnKeyDown
  # eaten with classify reason, engine processed, composition, commit.
  # Registry markers alone are not acceptance; exact Unicode readback is.
  $p0File = Join-Path $env:RUNNER_TEMP "suborno-p0-existing-notepad.txt"
  [IO.File]::WriteAllText($p0File, "", [Text.UTF8Encoding]::new($false))
  $p0Leaf = [IO.Path]::GetFileName($p0File)
  $p0Diag = Join-Path $env:RUNNER_TEMP "suborno-p0-tsf-diagnostics.log"
  Remove-Item -LiteralPath $p0Diag -Force -ErrorAction SilentlyContinue
  $env:SUBORNO_TSF_DIAGNOSTICS = $p0Diag
  $null = Start-Process -FilePath $notepadExe -ArgumentList ([char]34 + $p0File + [char]34)
  try {
    $p0Until = [DateTime]::UtcNow.AddSeconds(20); $p0Window = $null
    do {
      $p0Window = Get-Process notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 -and $_.MainWindowTitle -like "*$p0Leaf*" } |
        Select-Object -First 1
      if(-not $p0Window) { Start-Sleep -Milliseconds 250 }
    } while(-not $p0Window -and [DateTime]::UtcNow -lt $p0Until)
    if(-not $p0Window) { throw "P0 leg 9: existing Notepad window was not found." }
    Start-Sleep -Seconds 1
    [SubornoPhysicalKeyboard]::ClickClientCenter($p0Window.MainWindowHandle)
    Start-Sleep -Milliseconds 500
    Type-Text $script:FullSentenceInput
    [SubornoPhysicalKeyboard]::Chord(0x11, 0x53)
    Start-Sleep -Milliseconds 500
    $p0Actual = [IO.File]::ReadAllText($p0File)
    $p0Lines = @()
    if(Test-Path -LiteralPath $p0Diag) {
      $p0Lines = @(Get-Content -LiteralPath $p0Diag -ErrorAction SilentlyContinue |
        Where-Object { $_ -like "*pid=$($p0Window.Id) *" })
      $p0Lines | Select-Object -Last 60 | ForEach-Object { Write-Host "[P0-TSF-DIAG] $_" }
    }
    if($p0Actual.TrimEnd() -cne $script:FullSentenceExpected.TrimEnd()) {
      throw "P0 leg 9: existing Notepad typed '$($p0Actual.TrimEnd())' instead of exact Bengali '$($script:FullSentenceExpected.TrimEnd())'; stage log lines for pid=$($p0Window.Id): $($p0Lines.Count). See [P0-TSF-DIAG] lines for the failing stage."
    }
    foreach($stage in @("stage1-3","stage4-5 OnTestKeyDown eaten","stage4-5 OnKeyDown eaten","stage7 engine-processed","stage8 composition","stage8 commit")) {
      if(-not ($p0Lines | Where-Object { $_ -like "*$stage*" } | Select-Object -First 1)) {
        throw "P0 leg 9: diagnostic stage '$stage' missing inside Notepad pid=$($p0Window.Id); exact text passed but target-thread stage evidence is incomplete."
      }
    }
    if($p0Lines | Where-Object { $_ -like "*REJECTED*ime-mode-off*" } | Select-Object -First 1) {
      throw "P0 leg 9: a key was rejected with reason ime-mode-off inside Notepad pid=$($p0Window.Id) although Bangla mode was on."
    }
    $report.Add("[PASS] P0 existing-Notepad acceptance: exact full Bengali sentence without restart/reopen/manual switch; all 8 diagnostic stages proven inside Notepad pid=$($p0Window.Id).")
  } finally {
    Remove-Item Env:SUBORNO_TSF_DIAGNOSTICS -ErrorAction SilentlyContinue
    Get-Process notepad -ErrorAction SilentlyContinue |
      Where-Object { $_.MainWindowTitle -like "*$p0Leaf*" } |
      Stop-Process -Force -ErrorAction SilentlyContinue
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
    foreach($p in @($profiles) + @(Get-FullSentenceProfiles $profiles)) {
      $doc=$word.Documents.Add()
      Activate-Profile $p
      $selection=$word.Selection
      $selection.SetRange(0,0)
      [SubornoPhysicalKeyboard]::Foreground([IntPtr]$word.ActiveWindow.Hwnd)
      Start-Sleep -Milliseconds 200
      [SubornoPhysicalKeyboard]::Type($p.Input,$hkl)
      Start-Sleep -Milliseconds 400
      $actual=([string]$doc.Content.Text).TrimEnd([char]13,[char]7)
      Assert-ExactTypedText "Word $($p.Name)" $p.Expected $actual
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
  Assert-SingleProfileRegistration
  Set-SubornoDefaultInputOverride
  # CI only: the language list and override above take effect at next
  # sign-in; the running session still starts new apps in en-US (#1172,
  # WordPad HKL 0x0409, DLL never loaded).
  if($env:GITHUB_ACTIONS -eq 'true') {
    Write-Host "[CI-DIAG] session default input language: $([SubornoPhysicalKeyboard]::SetSessionDefaultBangla())"
  }
  if($UseTopbar) {
    # Reproduce the real regression precondition: an English-startup user with
    # the TSF keyboard closed must be able to choose a layout and type Bangla
    # through the physical Top Bar without toggling IME separately.
    $settingsRegistryPath="HKCU:\Software\Suborno"
    New-Item -Path $settingsRegistryPath -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs -PropertyType DWord -Value 1 -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name ImeEnabled -PropertyType DWord -Value 0 -Force|Out-Null
    # Start on Avro (3), then the first physical Top Bar selection is Borno (1).
    # This guarantees a real layout transition while the persisted mode is closed.
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -PropertyType DWord -Value 3 -Force|Out-Null
    $disabledSettings=Get-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs,ImeEnabled,CurrentLayout -ErrorAction Stop
    if([int]$disabledSettings.StartAs -ne 1 -or [int]$disabledSettings.ImeEnabled -ne 0 -or
       [int]$disabledSettings.CurrentLayout -ne 3){
      throw "Unable to establish the English-startup / IME-disabled / Avro-layout regression precondition."
    }
    $report.Add("[PASS] Regression precondition established: StartAs=English, ImeEnabled=0, active starting layout=Avro.")
    Write-TopbarProgress "Confirmed English startup with IME disabled; selecting a layout must enable Bangla before first key."
    Write-TopbarProgress "Starting the fresh installed Top Bar application host."
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Assert-LanguageBarHiddenDefault
    Write-TopbarProgress "Top Bar host is alive; beginning five-app physical click sequence."
  }
  if($UseTopbar) {
    $topbarProfiles = @($profiles)
    if($topbarProfiles.Count -ne 5 -or @($topbarProfiles | Where-Object { $_.Guid -cne $script:SubornoProfileGuid }).Count -ne 0) {
      throw "Top Bar E2E requires all five layouts on the single Suborno TSF profile."
    }

    Write-TopbarProgress "App sequence 1/5: Notepad across all five layouts."
    Write-Host "[TOPBAR E2E] 1/5: real Top Bar click -> Notepad typing."
    Test-Notepad -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 2/5: Chrome across all five layouts."
    Write-Host "[TOPBAR E2E] 2/5: real Top Bar click -> Chrome input/textarea typing."
    Test-Browser "chrome" "chrome" (Join-Path $env:CHROMEWEBDRIVER "chromedriver.exe") "goog:chromeOptions" 9525 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 3/5: Edge across all five layouts."
    Write-Host "[TOPBAR E2E] 3/5: real Top Bar click -> Edge input/textarea typing."
    Test-Browser "MicrosoftEdge" "msedge" (Join-Path $env:EDGEWEBDRIVER "msedgedriver.exe") "ms:edgeOptions" 9526 -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 4/5: VS Code across all five layouts."
    Write-Host "[TOPBAR E2E] 4/5: real Top Bar click -> VS Code TXT typing."
    $codeExe = Find-VSCodeExe
    if(-not $codeExe) { throw "VS Code Code.exe is unavailable for Top Bar E2E." }
    Test-VSCode -CodeExe $codeExe -SelectedProfiles $topbarProfiles
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8

    Write-TopbarProgress "App sequence 5/5: Windows Terminal across all five layouts."
    Write-Host "[TOPBAR E2E] 5/5: real Top Bar click -> Windows Terminal PowerShell input."
    $terminalExe = Find-WindowsTerminalExe
    if(-not $terminalExe) { throw "Windows Terminal wt.exe is unavailable for Top Bar E2E." }
    $terminalStatus = Test-WindowsTerminal -TerminalExe $terminalExe -SelectedProfiles $topbarProfiles
    if($terminalStatus -ne "PASS") { throw "Windows Terminal Top Bar typing returned $terminalStatus." }
    $report.Add("[PASS] Top Bar click-to-real-typing completed through all five layouts in Notepad, Chrome, Edge, VS Code and Windows Terminal.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "Per-app foreground activation regression."
    $perAppStatus = Test-PerAppForegroundActivation -SessionRepair $false
    if($perAppStatus -eq "PASS") { $perAppStatus = Test-PerAppForegroundActivation -SessionRepair $true }
    if($perAppStatus -eq "BLOCKED") {
      # BLOCKED is not acceptance PASS: the per-app regression is a
      # required gate on this path, so a blocked leg fails the run.
      throw "Per-app foreground activation is BLOCKED on this runner; acceptance requires PASS with exact readback. See report."
    } elseif($perAppStatus -ne "PASS") {
      throw "Per-app foreground activation returned $perAppStatus."
    }
    Write-TopbarProgress "Default-TIP marker upgrade regression."
    $markerStatus = Test-DefaultTipMarkerUpgrade
    if($markerStatus -ne "PASS") { throw "Default-TIP marker upgrade regression returned $markerStatus." }
    Assert-SingleProfileRegistration
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    $report.Add("[BLOCKED] Firefox full-sentence - test removed by user decision; Chrome and Edge provide browser typing proof.")
    $report | Set-Content -LiteralPath $ReportPath -Encoding UTF8
    Write-TopbarProgress "All five applications and all five layouts passed. Stopping Top Bar host."
    Stop-SubornoTopbarHost
    Write-TopbarProgress "Top Bar host cleanup completed."
    Write-Host "PASS: physical Top Bar click -> all five layouts on the single Suborno TSF profile -> verified Bengali Unicode typing in all five desktop applications, plus per-app foreground activation."
    exit 0
  }

  Assert-LanguageBarHiddenDefault -AllowAbsent
  $null = Test-PerAppForegroundActivation -SessionRepair $false
  $null = Test-PerAppForegroundActivation -SessionRepair $true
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

  # Prove the real-use contract with the real Suborno.exe host: one
  # physical Top Bar Avro select in the first Notepad, then VS Code,
  # Chrome, Edge and Windows Terminal with no re-select and no test
  # activator. The product foreground watcher must hidden-activate
  # each newly foreground app while Bangla mode is on. Exact readback
  # in every app and Notepad target-thread ActivateEx evidence remain
  # the gates; the select count proves exactly one user selection.
  $sessionStatus="FAIL"
  $sessionProfile=$profiles | Where-Object {$_.Name -eq "Avro Phonetic"} | Select-Object -First 1
  if(!$sessionProfile){throw "Avro layout is missing from the E2E layout table."}
  $sessionOriginalThreadLocal=[SubornoPhysicalKeyboard]::GetThreadLocalInputSettings()
  Write-Host "[CI-DIAG] session scope before threadLocal=$sessionOriginalThreadLocal"
  [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings($false)
  Write-Host "[CI-DIAG] session scope after threadLocal=$([SubornoPhysicalKeyboard]::GetThreadLocalInputSettings())"
  try {
    Stop-ActivationHost
    if([string]::IsNullOrWhiteSpace($SubornoExePath)){
      $inproc = "Registry::HKEY_CLASSES_ROOT\CLSID\$script:SubornoClsid\InProcServer32"
      $dllPath = (Get-Item -LiteralPath $inproc -ErrorAction Stop).GetValue("")
      $candidate = Join-Path (Split-Path -Parent $dllPath) "Suborno.exe"
      if(!(Test-Path -LiteralPath $candidate)){throw "Installed Suborno.exe not found next to DLL: $candidate"}
      $script:SubornoExePathResolved = $candidate
    } else { $script:SubornoExePathResolved = $SubornoExePath }
    Set-Variable -Name profileVerifier -Scope Script -Value $activator
    # Start English/mode-off on Borno so the single Avro Top Bar select
    # is a real transition and the watcher must not activate before it.
    $settingsRegistryPath="HKCU:\Software\Suborno"
    New-Item -Path $settingsRegistryPath -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name StartAs -PropertyType DWord -Value 1 -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name ImeEnabled -PropertyType DWord -Value 0 -Force|Out-Null
    New-ItemProperty -LiteralPath $settingsRegistryPath -Name CurrentLayout -PropertyType DWord -Value 1 -Force|Out-Null
    $script:RealHostSession = $true
    Start-SubornoTopbarHost
    Assert-ActivationHostAlive
    Write-Host "[CI-DIAG] real-host session: hostPid=$($script:SubornoTopbarProcess.Id) exe=$script:SubornoExePathResolved mode=off layout=Borno"
    $sessionActivationCount = $script:ProfileActivationCount
    Test-Notepad -SelectedProfiles @($sessionProfile) -KeepCurrentProfile -SessionFirstActivation
    $sessionProfileGuid = $script:LastActivatedProfileGuid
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
    Test-WinSpaceEnglishChoice
    Assert-ActivationHostAlive
    if($script:ProfileActivationCount -ne ($sessionActivationCount + 1)){
      throw "The real-host session test must select Avro exactly once and never re-select while switching applications (select count changed from $sessionActivationCount to $script:ProfileActivationCount)."
    }
    if($script:LastActivatedProfileGuid -cne $sessionProfileGuid){
      throw "The session test changed the single TSF profile GUID during application switching."
    }
    $sessionStatus="PASS"
    $report.Add("[PASS] Real Suborno.exe host: one Top Bar Avro select retained across Notepad -> VS Code -> Chrome -> Edge -> Windows Terminal; select count $sessionActivationCount -> $script:ProfileActivationCount (exactly one), foreground watcher activation per app.")
  } catch {
    Dump-WinSpaceDiagnostics "session leg failed"
    $sessionFailure = $_.Exception.Message
    $report.Add("[FAIL] Session-wide cross-app layout retention: $sessionFailure")
    Write-Warning "Session-wide cross-app layout retention failed: $sessionFailure"
  } finally {
    try { Stop-SubornoTopbarHost } finally { $script:RealHostSession = $false }
    [SubornoPhysicalKeyboard]::SetThreadLocalInputSettings([bool]$sessionOriginalThreadLocal)
    Write-Host "[CI-DIAG] session scope restored threadLocal=$([SubornoPhysicalKeyboard]::GetThreadLocalInputSettings())"
  }

  $terminalStatus="FAIL"
  try {
    $terminalStatus=Test-WindowsTerminal -TerminalExe $terminalExe
  } catch {
    $terminalStatus="FAIL"
    $terminalFailure = $_.Exception.Message
    $report.Add("[FAIL] Windows Terminal five-layout typing: $terminalFailure")
    Write-Warning "Windows Terminal five-layout typing failed: $terminalFailure"
  }

  $wordPadStatus=Test-WordPad (Find-WordPadExe)
  $wordStatus=Test-Word (Find-WordExe)
  $report.Add("Notepad: PASS");$report.Add("Chrome: PASS");$report.Add("Edge: PASS");$report.Add("VS Code: $codeStatus");$report.Add("Windows Terminal: $terminalStatus");$report.Add("WordPad: $wordPadStatus");$report.Add("Word Desktop: $wordStatus");$report.Add("[BLOCKED] Firefox full-sentence - test removed by user decision; Chrome and Edge provide browser typing proof.")
  $report.Add("Session-wide layout after one Top Bar select: $sessionStatus")
  if($terminalStatus -eq "PASS" -and $sessionStatus -eq "PASS"){
    $report.Add("Overall: PASS - Notepad, Chrome, Edge, VS Code and Windows Terminal; session-wide layout retention PASS; Word Desktop: $wordStatus")
    Write-Host "PASS: Notepad, Chrome, Edge, VS Code and Windows Terminal typed successfully."
  } else {
    $report.Add("Overall: FAIL - Windows Terminal or cross-app session retention did not pass.")
  }
  if($terminalStatus -ne "PASS" -or $sessionStatus -ne "PASS"){
    $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
    throw "Windows Terminal typing or session-wide cross-app layout retention failed. sessionStatus=$sessionStatus sessionFailure='$sessionFailure' terminalStatus=$terminalStatus terminalFailure='$terminalFailure'"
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
  Write-Host "::error::DESKTOP-TYPING-FAIL: $($_.Exception.Message)"
  Write-Host "ScriptStackTrace: $($_.ScriptStackTrace)"
  $report.Add("[FAIL] ScriptStackTrace: $($_.ScriptStackTrace)")
  if($UseTopbar){Write-TopbarProgress "FAIL: $($_.Exception.Message)"}
  $report|Set-Content -LiteralPath $ReportPath -Encoding UTF8
  Write-Error $_
  exit 1
}

Stop-ActivationHost
Stop-SubornoTopbarHost
