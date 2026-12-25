; SPDX-License-Identifier: GPL-3.0-or-later
; Copyright (C) Jubayer Hossain
; Suborno IME — Official 64-bit Windows Inno Setup Installer Script
; Canonical path: installer/windows/suborno_installer.iss

#ifndef StagingDir
  #define StagingDir "..\..\dist\staging-x64"
#endif

#ifndef OutputDir
  #define OutputDir "..\..\dist\installer"
#endif

#define MyAppName "Suborno"
#define MyAppVersion "1.0.8"
#define MyAppVersionFull "1.0.8.0"
#define MyAppPublisher "Suborno IME Contributors"
#define MyAppExeName "Suborno.exe"
#define MyTsfDllSourceName "SubornoIME.dll"
#define MyTsfDllName "SubornoIME.dll"
#define MyTsfClsid "{7E4A2D19-5B3C-489F-9A14-C2E8F1A07B32}"

[Setup]
; Stable AppId preserved across upgrades (never change between releases)
AppId={{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
VersionInfoVersion={#MyAppVersionFull}
VersionInfoProductName=Suborno IME
VersionInfoProductVersion={#MyAppVersionFull}
VersionInfoDescription=Suborno IME Native Bangla Input Setup (x64)
VersionInfoCopyright=Copyright (C) Jubayer Hossain; GPL-3.0-or-later; includes BornoTSF-derived components
DefaultDirName={autopf64}\{#MyAppName}
DefaultGroupName={#MyAppName}
; No destination-folder page: a user-writable install directory would let a
; non-admin replace the TSF DLL/host exe that elevated Setup registers and
; later unregisters. Fresh installs use the Program Files default above and
; upgrades reuse the recorded previous app directory. Residual risk: an
; administrator/deployment can still override with /DIR= (CI uses it for its
; temp install dir), and a previous install already in a user-writable
; directory is reused as-is; code below always derives paths from {app}.
DisableDirPage=yes
DisableReadyPage=yes
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE
OutputDir={#OutputDir}
OutputBaseFilename=Suborno-Setup-x64
SetupIconFile={#StagingDir}\assets\icons\suborno.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName=Suborno IME
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
; Suborno theme: red-green welcome banner with the dental-স logo and
; slogan, generated from the project identity (assets beside this
; script). Inno Setup limits: wizard images, icon, fonts and page
; colors only -- no custom window chrome or animation.
WizardImageFile=assets\wizard-large.bmp,assets\wizard-large-2x.bmp
WizardSmallImageFile=assets\wizard-small.bmp,assets\wizard-small-2x.bmp
WizardImageStretch=no
WizardImageBackColor=$F7FAF7
WizardSmallImageBackColor=$F7FAF7
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=admin
; An upgrade never asks the user to close applications and never blocks
; because the old TSF DLL is still mapped in Explorer or a text app
; (PC screenshot 2026-12-25: that block scared users). Setup asks only
; its own tray host to quit, unregisters the old server, renames the old
; DLL/host/cleanup binaries aside to unique *.delete-<random> names, and
; installs the new files under the original names; only the unique
; renamed names may be queued for deletion at the next restart. Open
; applications keep the old DLL in memory until they restart; new
; applications load the new one. Setup never force-closes applications
; or initiates an automatic reboot.
; During explicit uninstall the native helper renames the already-unregistered
; TSF DLL to a unique *.dll.delete-<random> name and deletes it immediately, or
; queues only that unique name for deletion at the next restart. The original
; DLL name is therefore free at once: everything is removed and Suborno can be
; reinstalled without restarting Windows (BUG-020/028).
CloseApplications=no
RestartApplications=no
AlwaysRestart=no
RestartIfNeededByRun=no
ChangesEnvironment=no
ChangesAssociations=yes
SetupLogging=yes
AllowNoIcons=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
; Calm, simple wording: no restart demand, no scary block text.
WelcomeLabel1=সুবর্ণ-এ স্বাগতম%nWelcome to Suborno
WelcomeLabel2=ভাষা আমার অধিকার, লেখা আমার শক্তি%n%nNext চাপলেই install/update হয়ে যাবে। কোনো app বন্ধ করতে হবে না, computer restart-ও লাগবে না। আপনার settings আর শেখা শব্দ থেকে যাবে।%n%nJust press Next. No need to close any app or restart your computer. Your settings and learned words stay safe.
FinishedHeadingLabel=হয়ে গেছে! Suborno is ready
FinishedLabelNoIcons=ইনস্টল সম্পন্ন হয়েছে! সুবর্ণ বাংলা কীবোর্ড এখন প্রস্তুত।%n%nটাইপ করুন: amar  →  আমার%nইংরেজিতে লিখুন, বাংলায় পান — এত সহজ!%n%nSuborno is ready. Type amar and get আমার.
FinishedLabel=ইনস্টল সম্পন্ন হয়েছে! সুবর্ণ বাংলা কীবোর্ড এখন প্রস্তুত।%n%nটাইপ করুন: amar  →  আমার%nইংরেজিতে লিখুন, বাংলায় পান — এত সহজ!%n%nSuborno is ready. Type amar and get আমার.
ClickFinish=বাংলা লেখা শুরু করুন।%nClick Finish to start typing Bangla.
ButtonNext=পরবর্তী >
ButtonBack=< পূর্ববর্তী
ButtonCancel=বাতিল করুন
ButtonFinish=বাংলা লেখা শুরু করুন
ButtonInstall=শুরু করুন
StatusExtractFiles=ইনস্টল হচ্ছে... ফাইল কপি হচ্ছে
WizardInstalling=ইনস্টল হচ্ছে
InstallingLabel=অনুগ্রহ করে একটু অপেক্ষা করুন। কয়েক মুহূর্ত লাগতে পারে।%nPlease wait a moment.
PreparingDesc=সুবর্ণ প্রস্তুত হচ্ছে, এক মুহূর্ত...%nSuborno is getting ready, one moment...
PreviousInstallNotCompleted=সুবর্ণ update প্রস্তুত হচ্ছে। আপনার settings আর শেখা শব্দ নিরাপদ।%n%nSuborno update is getting ready. Your settings and learned words are safe.
WizardLicense=লাইসেন্স
LicenseLabel=এগিয়ে যাওয়ার আগে নিচের গুরুত্বপূর্ণ তথ্যটি পড়ুন।
LicenseLabel3=সুবর্ণ বিনামূল্যের মুক্ত সফটওয়্যার (GPL-3.0-or-later)। নিচে পুরো লাইসেন্সের আইনি ইংরেজি পাঠ্য আছে; ইনস্টল করতে হলে শর্ত মেনে নিতে হবে।
LicenseAccepted=আমি শর্ত মেনে নিচ্ছি
LicenseNotAccepted=আমি শর্ত মানছি না
CannotContinue=আবার Setup চালালেই হবে।%nPlease run Setup again.

; No [Tasks] page: the reference flow has no additional-tasks screen.
; The desktop-icon choice lives as a checkbox on the Features page
; (DesktopIconCheck, unchecked by default as before) and gates the
; desktop shortcut through the DesktopIconWanted check function.

[Files]
; Staged x64 Release binaries only (no PDBs, no source files, no System32 copies)
Source: "{#StagingDir}\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\{#MyTsfDllSourceName}"; DestDir: "{app}"; DestName: "{#MyTsfDllName}"; Flags: ignoreversion 64bit
Source: "{#StagingDir}\{#MyTsfDllSourceName}"; DestName: "SubornoIMEBootstrap.dll"; Flags: dontcopy
Source: "{#StagingDir}\SubornoTsfCleanup.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\SubornoTsfCleanup.exe"; DestName: "SubornoTsfCleanupBootstrap.exe"; Flags: dontcopy
Source: "{#StagingDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\docs\KEYBOARD_LAYOUTS.md"; DestDir: "{app}\docs"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StagingDir}\docs\LICENSE_COMPLIANCE.md"; DestDir: "{app}\docs"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StagingDir}\assets\dictionaries\autocorrect.sbd"; DestDir: "{app}\assets\dictionaries"; Flags: ignoreversion
Source: "{#StagingDir}\assets\suggestion\lexicon.pack"; DestDir: "{app}\assets\suggestion"; Flags: ignoreversion
Source: "{#StagingDir}\assets\suggestion\nextword.tsv"; DestDir: "{app}\assets\suggestion"; Flags: ignoreversion
Source: "{#StagingDir}\assets\suggestion\provenance.json"; DestDir: "{app}\assets\suggestion"; Flags: ignoreversion
Source: "{#StagingDir}\assets\layouts\bn-khipro.mim"; DestDir: "{app}\assets\layouts"; Flags: ignoreversion
Source: "{#StagingDir}\assets\fonts\NotoSansBengali.ttf"; DestDir: "{app}\assets\fonts"; Flags: ignoreversion
Source: "{#StagingDir}\assets\fonts\NotoSansBengali.ttf"; DestDir: "{autofonts}"; FontInstall: "Noto Sans Bengali"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "{#StagingDir}\assets\fonts\OFL.txt"; DestDir: "{app}\licenses"; DestName: "NotoSansBengali-OFL.txt"; Flags: ignoreversion
Source: "{#StagingDir}\assets\icons\*"; DestDir: "{app}\assets\icons"; Flags: ignoreversion recursesubdirs

[Icons]
; IconFilename pins every shortcut to the Suborno.exe icon explicitly
; instead of relying on the shell inheriting the target's icon.
Name: "{group}\Suborno IME"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\Suborno Settings"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--settings"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\Suborno On-Screen Keyboard"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--osk"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Suborno IME"; Filename: "{app}\{#MyAppExeName}"; Check: DesktopIconWanted; IconFilename: "{app}\{#MyAppExeName}"


[Run]
; Input provisioning is NOT a [Run] entry: Inno Setup ignores [Run] exit
; codes, so a failed --provision-input used to end in a "successful"
; install with no Bangla input. Provisioning runs from [Code] in
; CurStepChanged(ssPostInstall) via ExecAsOriginalUser on EVERY install,
; including /VERYSILENT, and its exit code gates the success claim (see
; ProvisionInputForOriginalUser / GetCustomSetupExitCode below). The
; postinstall entries below only appear when provisioning succeeded.
; runasoriginaluser on both: the tray host and the documentation must
; start with the normally non-elevated credentials of the user who
; launched Setup, never the elevated admin account (a shellexec document
; open would otherwise run the handler elevated).
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Suborno"; Flags: nowait postinstall skipifsilent runasoriginaluser; Check: ProvisioningSucceeded
Filename: "{app}\docs\KEYBOARD_LAYOUTS.md"; Description: "Visit Documentation"; Flags: nowait postinstall shellexec skipifsilent unchecked runasoriginaluser; Check: ProvisioningSucceeded

[Registry]
; .sbd file association: Explorer shows "Suborno Binary Dictionary"
; with the Suborno icon instead of an unknown blank type. The
; extension is shared with unrelated software (Thunderbird mail
; folders, DNASTAR SeqBuilder, Superbase, discontinued Microsoft
; Office Accounting), so the ProgId is always registered (it only
; adds an "Open with" choice) but this elevated script NEVER claims
; the .sbd default and never reads the per-user UserChoice from its
; own HKCU: under over-the-shoulder UAC that HKCU is the admin
; account, so an elevated claim decision could override the real
; user's foreign association. The claim decision runs in the native
; helper as the original user (ClaimSbdAssociationForOriginalUser
; below, --claim-sbd-association-if-unclaimed): foreign UserChoice,
; foreign per-user Classes default, or foreign machine Classes
; default all preserve the existing association. Double-click
; verifies/describes the file; it never executes or edits the
; dictionary. Uninstall removes the ProgId, removes the per-user
; .sbd default only while it still points at our ProgId (native
; helper as the original user), and removes a legacy machine-wide
; claim from older installers only while it still points at our
; ProgId (RemoveSbdAssociationIfOurs), preserving any later choice.
Root: HKCR; Subkey: "Suborno.BinaryDictionary"; ValueType: string; ValueName: ""; ValueData: "Suborno Binary Dictionary"; Flags: uninsdeletekey
Root: HKCR; Subkey: "Suborno.BinaryDictionary\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"
Root: HKCR; Subkey: "Suborno.BinaryDictionary\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" --verify-dictionary ""%1"""
Root: HKCR; Subkey: ".sbd\OpenWithProgids"; ValueType: string; ValueName: "Suborno.BinaryDictionary"; ValueData: ""; Flags: uninsdeletevalue

[UninstallDelete]
Type: dirifempty; Name: "{app}\assets\icons"
Type: dirifempty; Name: "{app}\assets\fonts"
Type: dirifempty; Name: "{app}\assets\dictionaries"
Type: dirifempty; Name: "{app}\assets\layouts"
Type: dirifempty; Name: "{app}\assets"
Type: dirifempty; Name: "{app}\docs"
Type: dirifempty; Name: "{app}\licenses"
Type: dirifempty; Name: "{app}"

[Code]
{ ExecAsOriginalUser is documented as not supported at uninstall time
  (Inno Setup Pascal Scripting reference); calling it from
  InitializeUninstall raises a fatal runtime error (CI run
  51671685068: "Cannot call ExecAsOriginalUser function during
  Uninstall"). The green baseline used plain Exec in uninstall. This
  wrapper keeps original-user credentials during Setup (provision,
  upgrade preparation) and falls back to plain Exec during Uninstall,
  where no original-user token exists; per-user helper modes then run
  in the uninstalling account, the documented over-the-shoulder
  residual, instead of aborting the whole uninstall. }
function ExecForOriginalUserContext(const Filename, Params, WorkingDir: String;
  const ShowCmd: Integer; const Wait: TExecWait; var ResultCode: Integer): Boolean;
begin
  if IsUninstaller then
    Result := Exec(Filename, Params, WorkingDir, ShowCmd, Wait, ResultCode)
  else
    Result := ExecAsOriginalUser(Filename, Params, WorkingDir, ShowCmd, Wait, ResultCode);
end;
function CompareVersions(const V1, V2: String): Integer;
var
  P1, P2, I: Integer;
  S1, S2: String;
  N1, N2: Integer;
begin
  S1 := V1;
  S2 := V2;
  Result := 0;
  for I := 1 to 4 do
  begin
    P1 := Pos('.', S1);
    if P1 > 0 then begin N1 := StrToIntDef(Copy(S1, 1, P1 - 1), 0); Delete(S1, 1, P1); end
    else begin N1 := StrToIntDef(S1, 0); S1 := ''; end;

    P2 := Pos('.', S2);
    if P2 > 0 then begin N2 := StrToIntDef(Copy(S2, 1, P2 - 1), 0); Delete(S2, 1, P2); end
    else begin N2 := StrToIntDef(S2, 0); S2 := ''; end;

    if N1 > N2 then begin Result := 1; Exit; end;
    if N1 < N2 then begin Result := -1; Exit; end;
  end;
end;

function GetInstalledVersion(var InstalledVer: String): Boolean;
begin
  Result := RegQueryStringValue(
    HKLM64,
    'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}_is1',
    'DisplayVersion',
    InstalledVer);
end;


{ A previous version could queue Suborno files (or the install
  directory) in PendingFileRenameOperations. Inno Setup then refuses
  to continue at the Preparing page and demands a restart
  ("previous program removal was not completed", PC screenshot
  2026-12-25) -- exactly the scary block the owner banned. Those
  entries are ours alone: the files were renamed aside or are about
  to be replaced by this Setup, so clearing only Suborno entries
  (every other program's entries are preserved byte-for-byte) makes
  upgrade/reinstall work with no restart. Current versions never
  queue in-place names at all; this clears leftovers from older
  versions. Runs in InitializeSetup, before Inno's pending check. }
procedure ClearStalePendingOperationsForSuborno();
var
  PendingOperations, Remaining, SourcePath, DestinationPath: String;
  KeptOperations, CleanSource: String;
  SeparatorPosition: Integer;
  RemovedCount: Integer;
begin
  if not RegQueryMultiStringValue(
    HKLM64,
    'SYSTEM\CurrentControlSet\Control\Session Manager',
    'PendingFileRenameOperations',
    PendingOperations) then
    Exit;
  KeptOperations := '';
  RemovedCount := 0;
  Remaining := PendingOperations;
  while Remaining <> '' do
  begin
    SeparatorPosition := Pos(#0, Remaining);
    if SeparatorPosition > 0 then
    begin
      SourcePath := Copy(Remaining, 1, SeparatorPosition - 1);
      Delete(Remaining, 1, SeparatorPosition);
    end
    else
    begin
      SourcePath := Remaining;
      Remaining := '';
    end;
    DestinationPath := '';
    if Remaining <> '' then
    begin
      SeparatorPosition := Pos(#0, Remaining);
      if SeparatorPosition > 0 then
      begin
        DestinationPath := Copy(Remaining, 1, SeparatorPosition - 1);
        Delete(Remaining, 1, SeparatorPosition);
      end
      else
      begin
        DestinationPath := Remaining;
        Remaining := '';
      end;
    end;
    CleanSource := Lowercase(SourcePath);
    if Copy(CleanSource, 1, 4) = '\??\' then
      Delete(CleanSource, 1, 4);
    if (Pos('\suborno\', CleanSource) > 0) or
       (Pos('subornoime.dll', CleanSource) > 0) or
       (Pos('suborno.exe', CleanSource) > 0) or
       ((Pos('.delete-', CleanSource) > 0) and (Pos('suborno', CleanSource) > 0)) or
       (Pos('notosansbengali.ttf', CleanSource) > 0) then
    begin
      RemovedCount := RemovedCount + 1;
      Log('Cleared stale pending restart entry for Suborno: ' + SourcePath);
    end
    else
      KeptOperations := KeptOperations + SourcePath + #0 + DestinationPath + #0;
  end;
  if RemovedCount > 0 then
  begin
    if KeptOperations = '' then
      RegDeleteValue(HKLM64,
        'SYSTEM\CurrentControlSet\Control\Session Manager',
        'PendingFileRenameOperations')
    else
      RegWriteMultiStringValue(HKLM64,
        'SYSTEM\CurrentControlSet\Control\Session Manager',
        'PendingFileRenameOperations', KeptOperations);
    Log('Cleared ' + IntToStr(RemovedCount) +
        ' stale Suborno pending restart entries; no restart needed.');
  end;
end;

{ Reference-look custom drawing inside Inno: rounded light-green
  cards and pill buttons are owner-drawn panels (Win32 window regions),
  not Inno's rectangular VCL controls. The standard wizard buttons
  stay alive underneath (hidden) so every page transition, cancel
  confirmation and silent-mode path keeps Inno's own behaviour; the
  pills only forward clicks to them. }
function CreateRoundRectRgn(X1, Y1, X2, Y2, Width, Height: Integer): THandle;
  external 'CreateRoundRectRgn@gdi32.dll stdcall';
function SetWindowRgn(Handle: THandle; Region: THandle; Redraw: Boolean): Integer;
  external 'SetWindowRgn@user32.dll stdcall';
function SendMessageW(Handle: THandle; Msg, WParam, LParam: Integer): Integer;
  external 'SendMessageW@user32.dll stdcall';

procedure ApplyRoundedCorners(Control: TWinControl; Radius: Integer);
begin
  SetWindowRgn(Control.Handle,
    CreateRoundRectRgn(0, 0, Control.Width, Control.Height, Radius, Radius), True);
end;

var
  FeaturesPage: TWizardPage;
  UpdatePage: TWizardPage;
  PillNext: TPanel;
  PillBack: TPanel;
  PillCancel: TPanel;
  PillNextLabel: TLabel;
  PillBackLabel: TLabel;
  PillCancelLabel: TLabel;
  InstallTitleLabel: TLabel;
  InstallStep1Label: TNewStaticText;
  InstallStep2Label: TNewStaticText;
  InstallStep3Label: TNewStaticText;
  InstallPercentLabel: TLabel;
  InstallFileLabel: TLabel;
  DesktopIconCheck: TNewCheckBox;
  InstallSpinStep: Integer;

{ One pill button: rounded panel + centred label, both clickable. }
function MakePill(ParentControl: TWinControl; LeftPos, TopPos, WidthPos: Integer;
  const CaptionText: String; BgColor, FgColor: TColor; ClickHandler: TNotifyEvent;
  var LabelOut: TLabel): TPanel;
begin
  Result := TPanel.Create(ParentControl);
  Result.Parent := ParentControl;
  Result.Left := LeftPos;
  Result.Top := TopPos;
  Result.Width := WidthPos;
  Result.Height := ScaleY(32);
  Result.Color := BgColor;
  Result.ParentBackground := False;
  Result.BevelOuter := bvNone;
  Result.Caption := '';
  Result.Cursor := crHand;
  Result.OnClick := ClickHandler;
  ApplyRoundedCorners(Result, ScaleY(32));
  LabelOut := TLabel.Create(Result);
  LabelOut.Parent := Result;
  LabelOut.Left := 0;
  LabelOut.Top := ScaleY(6);
  LabelOut.Width := WidthPos;
  LabelOut.Height := ScaleY(20);
  LabelOut.AutoSize := False;
  LabelOut.Alignment := taCenter;
  { TNewStaticText/TLabel has no Transparent or ParentBackground
    property in Inno Pascal Script (ISCC: Unknown identifier);
    paint the pill colour so the label blends into the panel.
    ParentBackground exists only on TPanel/TWinControl. }
  LabelOut.Color := BgColor;
  LabelOut.Caption := CaptionText;
  LabelOut.Font.Name := 'Segoe UI';
  LabelOut.Font.Size := 10;
  LabelOut.Font.Color := FgColor;
  LabelOut.Cursor := crHand;
  LabelOut.OnClick := ClickHandler;
end;

procedure PillNextClick(Sender: TObject);
begin
  if WizardForm.NextButton.Enabled then
    WizardForm.NextButton.OnClick(WizardForm.NextButton);
end;

procedure PillBackClick(Sender: TObject);
begin
  if WizardForm.BackButton.Enabled then
    WizardForm.BackButton.OnClick(WizardForm.BackButton);
end;

procedure PillCancelClick(Sender: TObject);
begin
  if WizardForm.CancelButton.Enabled then
    WizardForm.CancelButton.OnClick(WizardForm.CancelButton);
end;

{ Mirror Inno's own button state onto the pills, then hide the
  rectangular originals. Called once at startup and from
  CurPageChanged, after Inno has updated the standard buttons. }
procedure SyncPillButtons();
var
  CaptionText: String;
begin
  if not Assigned(PillNext) then
    Exit;
  CaptionText := WizardForm.NextButton.Caption;
  StringChangeEx(CaptionText, '&', '', True);
  StringChangeEx(CaptionText, '>', '→', True);
  StringChangeEx(CaptionText, '<', '←', True);
  PillNextLabel.Caption := CaptionText;
  PillNext.Visible := WizardForm.NextButton.Visible;
  if WizardForm.NextButton.Enabled then
  begin
    PillNext.Color := $437A0B;
    PillNextLabel.Color := $437A0B;
  end
  else
  begin
    PillNext.Color := $BAC4B8;
    PillNextLabel.Color := PillNext.Color;
  end;
  CaptionText := WizardForm.BackButton.Caption;
  StringChangeEx(CaptionText, '&', '', True);
  StringChangeEx(CaptionText, '>', '→', True);
  StringChangeEx(CaptionText, '<', '←', True);
  PillBackLabel.Caption := CaptionText;
  PillBack.Visible := WizardForm.BackButton.Visible;
  CaptionText := WizardForm.CancelButton.Caption;
  StringChangeEx(CaptionText, '&', '', True);
  StringChangeEx(CaptionText, '>', '→', True);
  StringChangeEx(CaptionText, '<', '←', True);
  PillCancelLabel.Caption := CaptionText;
  PillCancel.Visible := WizardForm.CancelButton.Visible;
  WizardForm.NextButton.Visible := False;
  WizardForm.BackButton.Visible := False;
  WizardForm.CancelButton.Visible := False;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  SyncPillButtons();
end;

{ Installing screen: reference checklist + live percent. }
procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var
  Percent: Integer;
begin
  if not Assigned(InstallTitleLabel) then
    Exit;
  Percent := 0;
  if MaxProgress > 0 then
    Percent := (CurProgress * 100) div MaxProgress;
  InstallTitleLabel.Caption := 'ইনস্টল হচ্ছে...';
  if Assigned(InstallPercentLabel) then
    InstallPercentLabel.Caption :=
      'ইনস্টল হচ্ছে  •  ' + IntToStr(Percent) + '%';
  { Active-step spinner cycles on every progress callback; no timer
    thread, no message pump of our own inside Setup. }
  InstallSpinStep := (InstallSpinStep + 1) mod 4;
  if Percent >= 15 then
    InstallStep1Label.Caption := '✓  প্রোগ্রাম ফাইল কপি হচ্ছে'
  else if InstallSpinStep = 0 then
    InstallStep1Label.Caption := '◐  প্রোগ্রাম ফাইল কপি হচ্ছে'
  else if InstallSpinStep = 1 then
    InstallStep1Label.Caption := '◓  প্রোগ্রাম ফাইল কপি হচ্ছে'
  else if InstallSpinStep = 2 then
    InstallStep1Label.Caption := '◑  প্রোগ্রাম ফাইল কপি হচ্ছে'
  else
    InstallStep1Label.Caption := '◒  প্রোগ্রাম ফাইল কপি হচ্ছে';
  if Percent >= 55 then
    InstallStep2Label.Caption := '✓  বাংলা অভিধান যোগ হচ্ছে'
  else
    InstallStep2Label.Caption := '○  বাংলা অভিধান যোগ হচ্ছে';
  if Percent >= 90 then
    InstallStep3Label.Caption := '✓  কীবোর্ড সেটআপ হচ্ছে...'
  else
    InstallStep3Label.Caption := '○  কীবোর্ড সেটআপ হচ্ছে...';
end;

{ Rounded light-green card on a custom page surface. }
function MakeCard(Page: TWizardPage; LeftPos, TopPos, WidthPos, HeightPos: Integer): TPanel;
begin
  Result := TPanel.Create(WizardForm);
  Result.Parent := Page.Surface;
  Result.Left := LeftPos;
  Result.Top := TopPos;
  Result.Width := WidthPos;
  Result.Height := HeightPos;
  Result.Color := $E9F6EC;
  Result.ParentBackground := False;
  Result.BevelOuter := bvNone;
  Result.Caption := '';
  ApplyRoundedCorners(Result, ScaleY(18));
end;

function MakeCardLabel(Card: TPanel; TopPos, HeightPos: Integer;
  const Text: String; Bold: Boolean; FontSize: Integer): TNewStaticText;
begin
  Result := TNewStaticText.Create(WizardForm);
  Result.Parent := Card;
  Result.Left := ScaleX(12);
  Result.Top := ScaleY(TopPos);
  Result.Width := Card.Width - ScaleX(24);
  Result.Height := ScaleY(HeightPos);
  Result.AutoSize := False;
  Result.WordWrap := True;
  Result.Color := Card.Color;
  Result.Caption := Text;
  Result.Font.Name := 'Segoe UI';
  Result.Font.Size := FontSize;
  Result.Font.Color := $1C3020;
  if Bold then
    Result.Font.Style := [fsBold];
end;

{ Circular icon badge (reference feature/update/finished screens):
  a fully rounded panel with one centred glyph. Segoe UI Symbol
  carries the keyboard/sparkle/trash glyphs; the dental-স logo and
  the check mark render in Segoe UI itself. }
function MakeIconCircle(ParentControl: TWinControl; CenterX, TopPos,
  Diameter: Integer; BgColor, FgColor: TColor; const Glyph: String;
  GlyphSize: Integer): TPanel;
var
  GlyphLabel: TLabel;
begin
  Result := TPanel.Create(ParentControl);
  Result.Parent := ParentControl;
  Result.Left := CenterX - Diameter div 2;
  Result.Top := TopPos;
  Result.Width := Diameter;
  Result.Height := Diameter;
  Result.Color := BgColor;
  Result.ParentBackground := False;
  Result.BevelOuter := bvNone;
  Result.Caption := '';
  ApplyRoundedCorners(Result, Diameter);
  GlyphLabel := TLabel.Create(Result);
  GlyphLabel.Parent := Result;
  GlyphLabel.Left := 0;
  GlyphLabel.Top := (Diameter - ScaleY(GlyphSize + 8)) div 2;
  GlyphLabel.Width := Diameter;
  GlyphLabel.Height := ScaleY(GlyphSize + 8);
  GlyphLabel.AutoSize := False;
  GlyphLabel.Alignment := taCenter;
  GlyphLabel.Color := BgColor;
  GlyphLabel.Caption := Glyph;
  GlyphLabel.Font.Name := 'Segoe UI Symbol';
  GlyphLabel.Font.Size := GlyphSize;
  GlyphLabel.Font.Color := FgColor;
  GlyphLabel.Font.Style := [fsBold];
end;

{ One confetti piece on the finished screen (reference): a small
  rounded panel, dot or streamer. Static drawing only -- Inno has
  no animation timer inside Setup, and none is faked with threads. }
procedure MakeConfettiPiece(ParentControl: TWinControl;
  LeftPos, TopPos, WidthPos, HeightPos: Integer; PieceColor: TColor);
var
  Piece: TPanel;
begin
  Piece := TPanel.Create(ParentControl);
  Piece.Parent := ParentControl;
  Piece.Left := LeftPos;
  Piece.Top := TopPos;
  Piece.Width := WidthPos;
  Piece.Height := HeightPos;
  Piece.Color := PieceColor;
  Piece.ParentBackground := False;
  Piece.BevelOuter := bvNone;
  Piece.Caption := '';
  ApplyRoundedCorners(Piece, HeightPos);
end;

{ Soft card shadow: a grey rounded panel offset behind the card.
  Inno/VCL has no shadow property; this is the documented-safe
  approximation (plain panel, no subclassing, no external DLL). }
procedure MakeCardShadow(Page: TWizardPage; LeftPos, TopPos, WidthPos,
  HeightPos: Integer);
var
  Shadow: TPanel;
begin
  Shadow := TPanel.Create(WizardForm);
  Shadow.Parent := Page.Surface;
  Shadow.Left := LeftPos;
  Shadow.Top := TopPos + ScaleY(3);
  Shadow.Width := WidthPos;
  Shadow.Height := HeightPos;
  Shadow.Color := $DCE5DC;
  Shadow.ParentBackground := False;
  Shadow.BevelOuter := bvNone;
  Shadow.Caption := '';
  ApplyRoundedCorners(Shadow, ScaleY(18));
end;

procedure MakeCardLabelCentered(Card: TPanel; TopPos, HeightPos: Integer;
  const Text: String; Bold: Boolean; FontSize: Integer);
var
  Lbl: TLabel;
begin
  Lbl := TLabel.Create(WizardForm);
  Lbl.Parent := Card;
  Lbl.Left := ScaleX(12);
  Lbl.Top := ScaleY(TopPos);
  Lbl.Width := Card.Width - ScaleX(24);
  Lbl.Height := ScaleY(HeightPos);
  Lbl.AutoSize := False;
  Lbl.WordWrap := True;
  Lbl.Alignment := taCenter;
  Lbl.Color := Card.Color;
  Lbl.Caption := Text;
  Lbl.Font.Name := 'Segoe UI';
  Lbl.Font.Size := FontSize;
  Lbl.Font.Color := $1C3020;
  if Bold then
    Lbl.Font.Style := [fsBold];
end;

function MakeInfoLabel(Page: TWizardPage; TopPos: Integer;
  const Text: String; Bold: Boolean): TNewStaticText;
begin
  Result := TNewStaticText.Create(WizardForm);
  Result.Parent := Page.Surface;
  Result.Left := ScaleX(8);
  Result.Top := ScaleY(TopPos);
  Result.Width := Page.SurfaceWidth - ScaleX(16);
  Result.AutoSize := False;
  Result.WordWrap := True;
  Result.Height := ScaleY(44);
  Result.Caption := Text;
  Result.Font.Name := 'Segoe UI';
  Result.Font.Size := 10;
  if Bold then
    Result.Font.Style := [fsBold];
end;

function DesktopIconWanted(): Boolean;
begin
  Result := Assigned(DesktopIconCheck) and DesktopIconCheck.Checked;
end;

procedure InitializeWizard();
var
  ExistingVer: String;
  CardW: Integer;
  Card1: TPanel;
  Card2: TPanel;
  Card3: TPanel;
  InstallCard: TPanel;
  VersionPill: TPanel;
  VersionPillLabel: TLabel;
  FinishedCard: TPanel;
  AmarBox: TPanel;
  AmarBnBox: TPanel;
begin
  { Inno TColor literals are $BBGGRR, not CSS RRGGBB order
    (official Inno docs: color values are "$bbggrr"). Palette,
    CSS -> Inno: 006A4E->$4E6A00, C62828->$2828C6,
    0B7A43->$437A0B, 1B9E4B->$4B9E1B, ECF6E9->$E9F6EC,
    DFF2E2->$E2F2DF, FBE3E3->$E3E3FB, 20301C->$1C3020,
    E8EDE6->$E6EDE8, E4EAE2->$E2EAE4, B8C4BA->$BAC4B8.
    Writing the CSS order renders olive headings, a blue sparkle
    icon and a blue-tinted pink card; the contract test forbids
    the CSS-order literals. (No line here may start with the hash
    character: Inno's preprocessor would read it as a directive
    even inside this comment -- CI run 51791462676, line 692.) }
  WizardForm.Color := $F7FAF7;
  WizardForm.Font.Name := 'Segoe UI';
  WizardForm.Font.Size := 9;
  WizardForm.WelcomeLabel1.Font.Color := $4E6A00;
  WizardForm.WelcomeLabel1.Font.Size := 16;
  WizardForm.FinishedHeadingLabel.Font.Color := $4E6A00;
  WizardForm.FinishedHeadingLabel.Font.Size := 16;
  WizardForm.PageNameLabel.Font.Color := $4E6A00;

  { Screen 1 (reference): version pill under the welcome text. }
  VersionPill := TPanel.Create(WizardForm);
  VersionPill.Parent := WizardForm.WelcomePage;
  VersionPill.Left := WizardForm.WelcomeLabel2.Left;
  VersionPill.Top := WizardForm.WelcomeLabel2.Top +
    WizardForm.WelcomeLabel2.Height + ScaleY(10);
  VersionPill.Width := ScaleX(230);
  VersionPill.Height := ScaleY(28);
  VersionPill.Color := $E9F6EC;
  VersionPill.ParentBackground := False;
  VersionPill.BevelOuter := bvNone;
  VersionPill.Caption := '';
  ApplyRoundedCorners(VersionPill, ScaleY(28));
  VersionPillLabel := TLabel.Create(VersionPill);
  VersionPillLabel.Parent := VersionPill;
  VersionPillLabel.Left := 0;
  VersionPillLabel.Top := ScaleY(5);
  VersionPillLabel.Width := VersionPill.Width;
  VersionPillLabel.Height := ScaleY(18);
  VersionPillLabel.AutoSize := False;
  VersionPillLabel.Alignment := taCenter;
  VersionPillLabel.Color := $E9F6EC;
  VersionPillLabel.Caption :=
    '✓  সংস্করণ {#MyAppVersion}  •  Windows 10 / 11';
  VersionPillLabel.Font.Name := 'Segoe UI';
  VersionPillLabel.Font.Size := 9;
  VersionPillLabel.Font.Color := $4E6A00;

  { Screen 2 (reference): why Suborno -- three rounded cards. }
  FeaturesPage := CreateCustomPage(wpWelcome,
    'কেন সুবর্ণ বেছে নেবেন?',
    'বাংলা লেখাকে করুন আরও সহজ ও আনন্দের।');
  CardW := (FeaturesPage.SurfaceWidth - ScaleX(32)) div 3;
  MakeCardShadow(FeaturesPage, ScaleX(8), ScaleY(8), CardW, ScaleY(108));
  MakeCardShadow(FeaturesPage, ScaleX(16) + CardW, ScaleY(8), CardW, ScaleY(108));
  MakeCardShadow(FeaturesPage, ScaleX(24) + CardW * 2, ScaleY(8), CardW, ScaleY(108));
  Card1 := MakeCard(FeaturesPage, ScaleX(8), ScaleY(8), CardW, ScaleY(108));
  Card1.Color := $FFFFFF;
  Card1.ParentBackground := False;
  MakeIconCircle(Card1, CardW div 2, ScaleY(6), ScaleY(38),
    $E2F2DF, $4E6A00, '⌨', 16);
  MakeCardLabelCentered(Card1, 46, 22, 'সহজ টাইপিং', True, 11 );
  MakeCardLabelCentered(Card1, 68, 36,
    'ইংরেজি অক্ষরে লিখলেই বাংলা শব্দ সঙ্গে সঙ্গে।', False, 9 );
  Card2 := MakeCard(FeaturesPage, ScaleX(16) + CardW, ScaleY(8), CardW, ScaleY(108));
  Card2.Color := $FFFFFF;
  Card2.ParentBackground := False;
  MakeIconCircle(Card2, CardW div 2, ScaleY(6), ScaleY(38),
    $E3E3FB, $2828C6, '✨', 15);
  MakeCardLabelCentered(Card2, 46, 22, 'স্মার্ট সাজেশন', True, 11 );
  MakeCardLabelCentered(Card2, 68, 36,
    'সঠিক শব্দের সুন্দর সাজেশন ও অটো-কারেকশন।', False, 9 );
  Card3 := MakeCard(FeaturesPage, ScaleX(24) + CardW * 2, ScaleY(8), CardW, ScaleY(108));
  Card3.Color := $FFFFFF;
  Card3.ParentBackground := False;
  MakeIconCircle(Card3, CardW div 2, ScaleY(6), ScaleY(38),
    $E2F2DF, $4E6A00, '▣', 16);
  MakeCardLabelCentered(Card3, 46, 22, 'সব অ্যাপে চলে', True, 11 );
  MakeCardLabelCentered(Card3, 68, 36,
    'Word, Browser, Facebook, সব জায়গায় ব্যবহারযোগ্য।', False, 9 );
  DesktopIconCheck := TNewCheckBox.Create(WizardForm);
  DesktopIconCheck.Parent := FeaturesPage.Surface;
  DesktopIconCheck.Left := ScaleX(8);
  DesktopIconCheck.Top := ScaleY(138);
  DesktopIconCheck.Width := FeaturesPage.SurfaceWidth - ScaleX(16);
  DesktopIconCheck.Height := ScaleY(22);
  DesktopIconCheck.Caption := 'ডেস্কটপে সুবর্ণ-এর আইকন রাখুন';
  DesktopIconCheck.Checked := False;
  DesktopIconCheck.Font.Name := 'Segoe UI';
  DesktopIconCheck.Font.Size := 10;
  MakeInfoLabel(FeaturesPage, 118,
    '✓ হালকা ও দ্রুত      ✓ ইন্টারনেট ছাড়াই চলে      ✓ সম্পূর্ণ ফ্রি', False);

  { Screen 4 (reference): update page, only when a previous version
    is installed. No restart, no closing applications. }
  if GetInstalledVersion(ExistingVer) then
  begin
    UpdatePage := CreateCustomPage(FeaturesPage.ID,
      'আপনার সুবর্ণ হালনাগাদ আছে',
      'আপনি সর্বশেষ সংস্করণ ব্যবহার করছেন। নতুন কোনো আপডেট নেই।');
    MakeIconCircle(UpdatePage.Surface,
      UpdatePage.SurfaceWidth div 2, ScaleY(0), ScaleY(40),
      $4E6A00, $FFFFFF, 'স', 16);
    Card1 := MakeCard(UpdatePage, ScaleX(8), ScaleY(48),
      UpdatePage.SurfaceWidth - ScaleX(16), ScaleY(64));
    MakeCardLabel(Card1, 10, 26,
      '✓  সুবর্ণ বাংলা কীবোর্ড', True, 11);
    if CompareVersions(ExistingVer, '{#MyAppVersion}') >= 0 then
      MakeCardLabel(Card1, 36, 24,
        'সংস্করণ ' + ExistingVer + ' (সর্বশেষ)  ✓ আপডেটেড', False, 10)
    else
      MakeCardLabel(Card1, 36, 24,
        'সংস্করণ ' + ExistingVer + ' থেকে {#MyAppVersion} হচ্ছে', False, 10);
    Card2 := MakeCard(UpdatePage, ScaleX(8), ScaleY(124),
      UpdatePage.SurfaceWidth - ScaleX(16), ScaleY(76));
    MakeCardLabel(Card2, 10, 26,
      '✓  পুনরায় চালু করার প্রয়োজন নেই', True, 11);
    MakeCardLabel(Card2, 36, 36,
      'আপনি এখনই লিখতে পারবেন, আপনার কাজে কোনো ব্যাঘাত হবে না। ' +
      'কোনো app বন্ধ করতে হবে না। Settings আর শেখা শব্দ থেকে যাবে।',
      False, 10);
  end;

  { Screen 3 (reference): logo, centred title, rounded green gauge,
    percent row, checklist card. Inno's own ProgressGauge stays the
    real progress source; only its colours/shape/position change
    (PBM_SETBARCOLOR=1033, PBM_SETBKCOLOR=8193, documented Win32
    progress-bar messages). Status/Filename labels are hidden so
    the reference layout is not duplicated underneath. }
  MakeIconCircle(WizardForm.InstallingPage,
    WizardForm.InstallingPage.Width div 2, ScaleY(2), ScaleY(40),
    $4E6A00, $FFFFFF, 'স', 16);
  WizardForm.StatusLabel.Visible := False;
  WizardForm.FilenameLabel.Visible := False;
  WizardForm.ProgressGauge.Left := ScaleX(8);
  WizardForm.ProgressGauge.Width :=
    WizardForm.InstallingPage.Width - ScaleX(16);
  WizardForm.ProgressGauge.Top := ScaleY(104);
  WizardForm.ProgressGauge.Height := ScaleY(14);
  ApplyRoundedCorners(WizardForm.ProgressGauge, ScaleY(14));
  SendMessageW(WizardForm.ProgressGauge.Handle, 1033, 0, $437A0B);
  SendMessageW(WizardForm.ProgressGauge.Handle, 8193, 0, $E2EAE4);
  InstallPercentLabel := TLabel.Create(WizardForm);
  InstallPercentLabel.Parent := WizardForm.InstallingPage;
  InstallPercentLabel.Left := ScaleX(8);
  InstallPercentLabel.Top := ScaleY(124);
  InstallPercentLabel.Width := ScaleX(220);
  InstallPercentLabel.Height := ScaleY(18);
  InstallPercentLabel.AutoSize := False;
  InstallPercentLabel.Color := $F7FAF7;
  InstallPercentLabel.Caption := 'ইনস্টল হচ্ছে  •  0%';
  InstallPercentLabel.Font.Name := 'Segoe UI';
  InstallPercentLabel.Font.Size := 9;
  InstallFileLabel := TLabel.Create(WizardForm);
  InstallFileLabel.Parent := WizardForm.InstallingPage;
  InstallFileLabel.Left := WizardForm.InstallingPage.Width - ScaleX(188);
  InstallFileLabel.Top := ScaleY(124);
  InstallFileLabel.Width := ScaleX(180);
  InstallFileLabel.Height := ScaleY(18);
  InstallFileLabel.AutoSize := False;
  InstallFileLabel.Alignment := taRightJustify;
  InstallFileLabel.Color := $F7FAF7;
  InstallFileLabel.Caption := 'ফাইল কপি হচ্ছে...';
  InstallFileLabel.Font.Name := 'Segoe UI';
  InstallFileLabel.Font.Size := 9;
  InstallFileLabel.Font.Color := $6B7A6B;
  InstallCard := TPanel.Create(WizardForm);
  InstallCard.Parent := WizardForm.InstallingPage;
  InstallCard.Left := ScaleX(8);
  InstallCard.Top := ScaleY(150);
  InstallCard.Width := WizardForm.InstallingPage.Width - ScaleX(16);
  InstallCard.Height := ScaleY(96);
  InstallCard.Color := $E9F6EC;
  InstallCard.ParentBackground := False;
  InstallCard.BevelOuter := bvNone;
  InstallCard.Caption := '';
  ApplyRoundedCorners(InstallCard, ScaleY(18));
  InstallTitleLabel := TLabel.Create(WizardForm);
  InstallTitleLabel.Parent := WizardForm.InstallingPage;
  InstallTitleLabel.Left := ScaleX(8);
  InstallTitleLabel.Top := ScaleY(48);
  InstallTitleLabel.Width := WizardForm.InstallingPage.Width - ScaleX(16);
  InstallTitleLabel.Height := ScaleY(28);
  InstallTitleLabel.AutoSize := False;
  InstallTitleLabel.Alignment := taCenter;
  InstallTitleLabel.Color := $F7FAF7;
  InstallTitleLabel.Caption := 'ইনস্টল হচ্ছে...';
  InstallTitleLabel.Font.Name := 'Segoe UI';
  InstallTitleLabel.Font.Size := 15;
  InstallTitleLabel.Font.Style := [fsBold];
  InstallTitleLabel.Font.Color := $1C3020;
  InstallStep1Label := MakeCardLabel(InstallCard, 12, 20,
    '○  প্রোগ্রাম ফাইল কপি হচ্ছে', False, 10);
  InstallStep2Label := MakeCardLabel(InstallCard, 38, 20,
    '○  বাংলা অভিধান যোগ হচ্ছে', False, 10);
  InstallStep3Label := MakeCardLabel(InstallCard, 64, 20,
    '○  কীবোর্ড সেটআপ হচ্ছে...', False, 10);

  { Screen 5 (reference): green check circle + amar -> আমার card.
    Inno's FinishedLabel is hidden (its text lives in the card);
    the post-install RunList checkboxes stay visible below. }
  MakeIconCircle(WizardForm.FinishedPage,
    WizardForm.FinishedPage.Width div 2, ScaleY(2), ScaleY(48),
    $4B9E1B, $FFFFFF, '✓', 20);
  { Reference confetti around the check circle: brand red/green plus
    yellow, pink, teal and orange pieces, all $BBGGRR (see palette
    note below). Positions are page-width fractions so they stay
    clear of the centred circle at any DPI. }
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 6) div 100, ScaleY(10),
    ScaleX(9), ScaleY(9), $2828C6);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 14) div 100, ScaleY(34),
    ScaleX(16), ScaleY(5), $4CC9F2);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 24) div 100, ScaleY(8),
    ScaleX(8), ScaleY(8), $437A0B);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 33) div 100, ScaleY(30),
    ScaleX(7), ScaleY(7), $C299F2);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 64) div 100, ScaleY(26),
    ScaleX(8), ScaleY(8), $CAB72A);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 73) div 100, ScaleY(6),
    ScaleX(16), ScaleY(5), $2828C6);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 83) div 100, ScaleY(32),
    ScaleX(9), ScaleY(9), $437A0B);
  MakeConfettiPiece(WizardForm.FinishedPage,
    (WizardForm.FinishedPage.Width * 92) div 100, ScaleY(12),
    ScaleX(7), ScaleY(7), $4A99F2);
  WizardForm.FinishedLabel.Visible := False;
  WizardForm.FinishedHeadingLabel.Top := ScaleY(58);
  WizardForm.RunList.Top := ScaleY(232);
  FinishedCard := TPanel.Create(WizardForm);
  FinishedCard.Parent := WizardForm.FinishedPage;
  FinishedCard.Left := ScaleX(8);
  FinishedCard.Top := ScaleY(118);
  FinishedCard.Width := WizardForm.FinishedPage.Width - ScaleX(16);
  FinishedCard.Height := ScaleY(104);
  FinishedCard.Color := $E9F6EC;
  FinishedCard.ParentBackground := False;
  FinishedCard.BevelOuter := bvNone;
  FinishedCard.Caption := '';
  ApplyRoundedCorners(FinishedCard, ScaleY(18));
  MakeCardLabel(FinishedCard, 8, 20, 'টাইপ করুন:', True, 10);
  AmarBox := TPanel.Create(WizardForm);
  AmarBox.Parent := FinishedCard;
  AmarBox.Left := ScaleX(16);
  AmarBox.Top := ScaleY(34);
  AmarBox.Width := ScaleX(130);
  AmarBox.Height := ScaleY(38);
  AmarBox.Color := $FFFFFF;
  AmarBox.ParentBackground := False;
  AmarBox.BevelOuter := bvNone;
  AmarBox.Caption := '';
  ApplyRoundedCorners(AmarBox, ScaleY(12));
  MakeCardLabel(AmarBox, 7, 24, 'amar', False, 13);
  MakeCardLabelCentered(FinishedCard, 40, 24, '→', True, 14);
  AmarBnBox := TPanel.Create(WizardForm);
  AmarBnBox.Parent := FinishedCard;
  AmarBnBox.Left := FinishedCard.Width - ScaleX(166);
  AmarBnBox.Top := ScaleY(34);
  AmarBnBox.Width := ScaleX(150);
  AmarBnBox.Height := ScaleY(38);
  AmarBnBox.Color := $E2F2DF;
  AmarBnBox.ParentBackground := False;
  AmarBnBox.BevelOuter := bvNone;
  AmarBnBox.Caption := '';
  ApplyRoundedCorners(AmarBnBox, ScaleY(12));
  MakeCardLabel(AmarBnBox, 4, 30, 'আমার  ✓', True, 16);
  MakeCardLabel(FinishedCard, 78, 20,
    'ইংরেজিতে লিখুন, বাংলায় পান — এত সহজ!', False, 10);

  { Pill Next / Back / Cancel over the standard button row.
    Silent installs never show the wizard; skip the drawing there. }
  if not WizardSilent() then
  begin
    PillCancel := MakePill(WizardForm, WizardForm.BackButton.Left - ScaleX(12),
      WizardForm.CancelButton.Top - ScaleY(4),
      WizardForm.CancelButton.Width + ScaleX(12), 'বাতিল করুন',
      $F7FAF7, $1C3020, @PillCancelClick, PillCancelLabel);
    PillBack := MakePill(WizardForm, WizardForm.NextButton.Left - ScaleX(12),
      WizardForm.BackButton.Top - ScaleY(4),
      WizardForm.BackButton.Width + ScaleX(12), 'পূর্ববর্তী',
      $E6EDE8, $1C3020, @PillBackClick, PillBackLabel);
    PillNext := MakePill(WizardForm, WizardForm.CancelButton.Left - ScaleX(20),
      WizardForm.NextButton.Top - ScaleY(4),
      WizardForm.NextButton.Width + ScaleX(20), 'পরবর্তী',
      $437A0B, $FFFFFF, @PillNextClick, PillNextLabel);
    PillNextLabel.Font.Style := [fsBold];
    SyncPillButtons();
  end;
end;

function InitializeSetup(): Boolean;
var
  ExistingVer: String;
begin
  Result := True;

  { The single TSF profile uses the Bangla (Bangladesh) identity (0x0845)
    with the standard US keyboard table as substitute layout. Proven on a
    real Windows 10 PC (2026-12-23): under 0x0409 CUAS apps never
    dispatched keys to the sink; under 0x0845 Notepad types Bangla.
    Setup installs no Bengali language pack and does not change the
    display language; Windows may show a Bangla input entry for the
    profile, and uninstall removes it and restores English. }
  ClearStalePendingOperationsForSuborno();
  Log('No Windows language prerequisite: installing without modifying the user language list or keyboard configuration.');

  { Prevent silent downgrades over a newer existing version }
  if GetInstalledVersion(ExistingVer) then
  begin
    if CompareVersions(ExistingVer, '{#MyAppVersion}') > 0 then
    begin
      if WizardSilent() then
      begin
        Log('Blocked silent downgrade from ' + ExistingVer + ' to {#MyAppVersion}');
        Result := False;
        Exit;
      end;
      if MsgBox('A newer version of Suborno IME (' + ExistingVer + ') is already installed. Continue anyway?',
                mbConfirmation, MB_YESNO) = IDNO then
      begin
        Result := False;
        Exit;
      end;
    end;
  end;

end;

function IsTsfProfileRegistered(const ProfileGuid: String): Boolean;
var
  ProfileKey: String;
begin
  ProfileKey := 'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile\0x00000845\' + ProfileGuid;
  Result := RegKeyExists(HKLM64, ProfileKey);
end;

{ Stale profile under the previous 0x0409 langid (older builds). }
function IsStaleTsfProfileRegistered(const ProfileGuid: String): Boolean;
begin
  Result := RegKeyExists(HKLM64,
    'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile\0x00000409\' + ProfileGuid);
end;


function VerifyTsfRegistration(IsFinalVerification: Boolean): Boolean;
var
  InprocVal: String;
begin
  Result := False;
  if not RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32', '', InprocVal) then
  begin
    if IsFinalVerification then
      Log('ERROR: COM CLSID {#MyTsfClsid} InProcServer32 missing after explicit registration.')
    else
      Log('INFO: COM CLSID is not registered yet; explicit 64-bit registration will be attempted.');
    Exit;
  end;
  if CompareText(InprocVal, ExpandConstant('{app}\{#MyTsfDllName}')) <> 0 then
  begin
    if IsFinalVerification then
      Log('ERROR: COM InProcServer32 points to an unexpected DLL path: ' + InprocVal)
    else
      Log('INFO: COM InProcServer32 currently points to a different DLL; the installed TSF will be registered explicitly.');
    Exit;
  end;

  { Single-profile contract: only ...E501 is registered; legacy per-layout
    profiles ...E502-...E505 must be absent (upgrade cleanup). }
  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}') then
  begin
    if IsFinalVerification then
      Log('ERROR: Single Suborno profile is missing after explicit registration.')
    else
      Log('INFO: Single Suborno profile is not registered yet; explicit registration will be attempted.');
    Exit;
  end;
  if IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}') then
  begin
    if IsFinalVerification then
      Log('ERROR: Legacy per-layout profile remains registered after explicit registration.')
    else
      Log('INFO: Legacy per-layout profile present; explicit registration will clean it up.');
    Exit;
  end;

  Result := True;
end;

procedure RollbackRegistration();
var
  ResultCode: Integer;
  DllPath: String;
begin
  DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
  if FileExists(DllPath) then
  begin
    Exec(ExpandConstant('{sys}\regsvr32.exe'), '/u /s "' + DllPath + '"', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
end;

function ResolveCleanupExecutable(AllowBootstrap: Boolean;
  var CleanupExecutable: String): Boolean;
begin
  Result := False;

  if AllowBootstrap then
  begin
    { Install/upgrade preflight always uses the helper embedded in THIS
      Setup, never the previously installed copy: an older installed
      helper may not understand current flags (e.g. --rename-for-upgrade) and
      must not be the binary elevated Setup trusts to rename binaries
      or delete DLLs during an upgrade. The current helper is copied
      into the application folder before setup completes; the uninstaller
      (AllowBootstrap=False) always runs that installed copy and never
      extracts a temp file. }
    ExtractTemporaryFile('SubornoTsfCleanupBootstrap.exe');
    CleanupExecutable := ExpandConstant('{tmp}\SubornoTsfCleanupBootstrap.exe');
    if not FileExists(CleanupExecutable) then
    begin
      Log('ERROR: Embedded native TSF cleanup bootstrap could not be extracted.');
      Exit;
    end;
    Result := True;
    Exit;
  end;

  CleanupExecutable := ExpandConstant('{app}\SubornoTsfCleanup.exe');
  if FileExists(CleanupExecutable) then
  begin
    Result := True;
    Exit;
  end;

  Log('ERROR: Installed native TSF cleanup helper is missing during uninstall: ' + CleanupExecutable);
end;

{ Ask only Suborno's own tray host to quit before an upgrade replaces
  Suborno.exe. Best-effort and never blocking: if the host does not
  quit, the rename-aside step below still frees the original exe name
  (a running image can be renamed); the old host then keeps running
  until it exits or the user signs in again, and the single-instance
  mutex prevents two hosts. User applications are never closed or
  even asked. }
procedure RequestInstalledHostQuitForUpgrade();
var
  ResultCode: Integer;
  AppExecutable: String;
begin
  AppExecutable := ExpandConstant('{app}\{#MyAppExeName}');
  if not FileExists(AppExecutable) then
    Exit;
  if ExecForOriginalUserContext(AppExecutable, '--quit', '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) and (ResultCode = 0) then
    Log('Suborno tray host quit cleanly before upgrade.')
  else
    Log('Suborno tray host did not confirm quit before upgrade; ' +
        'continuing with rename-aside (no application will be closed).');
end;

{ Rename the previous DLL/host/cleanup binaries aside to unique
  *.delete-<random> names so the new files can be installed under the
  original names even while the old DLL is still mapped in Explorer
  or a text application. Only the unique renamed names may be queued
  for deletion at the next restart, so a later install can never lose
  its new DLL to a stale pending-delete entry. }
function RenameInstalledBinariesForUpgrade(var ErrorMessage: String): Boolean;
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  Result := False;
  if not ResolveCleanupExecutable(True, CleanupExecutable) then
  begin
    ErrorMessage := 'Suborno update could not start. Your settings and ' +
      'learned words are safe; please run Setup again.';
    Exit;
  end;
  if not Exec(CleanupExecutable,
              '"' + ExpandConstant('{app}') + '" --rename-for-upgrade',
              '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or
     (ResultCode <> 0) then
  begin
    Log('Native helper could not rename previous binaries aside for ' +
        'upgrade. Exit code: ' + IntToStr(ResultCode));
    ErrorMessage := 'Suborno update could not finish preparing. Your ' +
      'settings and learned words are safe; please run Setup again.';
    Exit;
  end;
  Log('Previous Suborno binaries renamed aside; original names are ' +
      'free for the new files without closing any application.');
  Result := True;
end;

function UnregisterInstalledTsfServer(var ErrorMessage: String;
  AllowBootstrap: Boolean): Boolean;
var
  ResultCode: Integer;
  DllPath: String;
  ExpectedDllPath: String;
  PreviousDllPath: String;
begin
  Result := False;

  { Trust boundary for every regsvr32 call below: the DLL argument is
    NEVER taken from the registry. HKCR is a merged view, so a
    medium-integrity process can shadow
    HKCU\Software\Classes\CLSID\...\InProcServer32 for the same account;
    passing that string to elevated regsvr32 /u would load and execute
    an attacker-chosen DLL as administrator (and a quote in the value
    could inject extra regsvr32 arguments). The only paths ever passed
    are the bootstrap DLL embedded in this Setup (upgrade) or exactly
    (app)\(#MyTsfDllName) (uninstall); the registry value is only
    compared against that exact app DLL path, and any mismatch fails
    closed without running it or deleting program files. A Windows
    path cannot contain a double-quote, so the canonical path also
    cannot break out of the quoted regsvr32 argument. }
  if AllowBootstrap then
  begin
    { Use the new TSF DLL's unregistration implementation during upgrades.
      Older versions removed only 0x0409 profiles; this current bootstrap
      unregisters only the installed Suborno TSF server profiles. }
    ExtractTemporaryFile('SubornoIMEBootstrap.dll');
    DllPath := ExpandConstant('{tmp}\SubornoIMEBootstrap.dll');
    if not FileExists(DllPath) then
    begin
      ErrorMessage := 'The embedded Suborno TSF migration bootstrap could not be extracted.';
      Exit;
    end;
  end
  else
  begin
    ExpectedDllPath := ExpandConstant('{app}\{#MyTsfDllName}');
    PreviousDllPath := '';
    if RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32',
                           '', PreviousDllPath) then
    begin
      if CompareText(PreviousDllPath, ExpectedDllPath) <> 0 then
      begin
        ErrorMessage := 'The Suborno TSF registration points to an unexpected DLL: ' +
          PreviousDllPath + '. Uninstall has stopped without running it or deleting program files.';
        Log('ERROR: HKCR InProcServer32 does not exactly match the installed app DLL ' +
          ExpectedDllPath + '; refusing to pass the registry path to regsvr32.');
        Exit;
      end;
      { Use the canonical exact app path, not the registry string. }
      DllPath := ExpectedDllPath;
      if not FileExists(DllPath) then
      begin
        ErrorMessage := 'The Suborno TSF registration points to a missing DLL: ' + DllPath;
        Exit;
      end;
    end
    else
      DllPath := ExpectedDllPath;
  end;

  if FileExists(DllPath) then
  begin
    Log('Unregistering Suborno TSF server and legacy profiles: ' + DllPath);
    if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
                '/u /s "' + DllPath + '"', '', SW_HIDE,
                ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
    begin
      ErrorMessage := 'Windows could not unregister the Suborno TSF component. No Suborno files were removed.';
      Log('TSF unregistration failed. Exit code: ' + IntToStr(ResultCode));
      Exit;
    end;
  end;

  { The TSF manager may retain an empty per-CLSID container key after the
    final profile/category has been removed. Verify actual COM registration
    and all known Suborno language-profile keys instead of treating that
    harmless empty container as an active TSF registration. }
  if RegKeyExists(HKCR64, 'CLSID\{#MyTsfClsid}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}') or
     IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}') or
     IsStaleTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}') then
  begin
    ErrorMessage := 'A Suborno COM CLSID or language profile remains registered in Windows. Uninstall has stopped without deleting program files.';
    Log('Suborno COM CLSID or a known TSF language profile remains after DllUnregisterServer.');
    Exit;
  end;

  Result := True;
end;

{ Upgrade-only rollback for the PrepareToInstall failure window: if
  unregistration succeeded (or partly succeeded) and a later Prepare
  step then fails, the previous DLL file is still in (app) but no
  longer registered, so Bangla typing would stay dead until Setup is
  re-run. Re-registering that exact previous DLL restores the old
  working state before Setup reports the failure. The path passed to
  regsvr32 is always the canonical (app)\(#MyTsfDllName), never a
  registry value (same trust boundary as
  UnregisterInstalledTsfServer). Attempted is False on a fresh install
  with no previous DLL, where there is nothing to restore. This is
  deliberately NOT called from the uninstall path: uninstall must
  never re-register what it just removed. It also does not make the
  upgrade transactional once the rename-aside below has succeeded; see
  docs/TRANSACTIONAL_UPGRADE_DESIGN.md for the remaining window and
  the full backup/journal design. }
function RestorePreviousTsfRegistration(var Attempted: Boolean): Boolean;
var
  ResultCode: Integer;
  DllPath: String;
  InprocVal: String;
begin
  Result := False;
  Attempted := False;
  DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
  if not FileExists(DllPath) then
    Exit;
  Attempted := True;
  Log('Restoring previous Suborno TSF registration after upgrade ' +
      'preparation failed: ' + DllPath);
  if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
              '/s "' + DllPath + '"', '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
  begin
    Log('ERROR: Previous TSF registration could not be restored. ' +
        'Exit code: ' + IntToStr(ResultCode));
    Exit;
  end;
  { The previous version may have registered the single profile under
    0x0845 or, for very old builds, the stale 0x0409 identity; either
    one is the restored old state. Verify by readback that the CLSID
    points at the canonical DLL and a known profile exists. }
  if not RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32',
                             '', InprocVal) or
     (CompareText(InprocVal, DllPath) <> 0) or
     (not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}') and
      not IsStaleTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}')) then
  begin
    Log('ERROR: Previous TSF registration restore could not be ' +
        'verified by registry readback.');
    Exit;
  end;
  Log('Previous Suborno TSF registration restored and verified.');
  Result := True;
end;

function PrepareExistingSubornoInstallation(var ErrorMessage: String;
  AllowBootstrap: Boolean): Boolean;
var
  CleanupExecutable: String;
  RestoreAttempted: Boolean;
begin
  Result := False;

  if AllowBootstrap then
  begin
    { Preflight BEFORE anything destructive: prove both embedded
      bootstraps can be extracted while the old installation is still
      fully intact, before the host is asked to quit or anything is
      unregistered or renamed. This
      does not make the upgrade transactional: once unregistration and
      the rename-aside below succeed, a later failure/cancel has no rollback
      to the old version (recovery is re-running this Setup, which
      reinstalls over the partial state). The narrower window where
      unregistration succeeded but a Prepare step then fails IS rolled
      back by RestorePreviousTsfRegistration below; the full
      backup/journal design for the remaining window is in
      docs/TRANSACTIONAL_UPGRADE_DESIGN.md. }
    if not ResolveCleanupExecutable(True, CleanupExecutable) then
    begin
      ErrorMessage := 'Suborno update could not start. Your settings and learned words are safe; please run Setup again.';
      Log(ErrorMessage);
      Exit;
    end;
    ExtractTemporaryFile('SubornoIMEBootstrap.dll');
    if not FileExists(ExpandConstant('{tmp}\SubornoIMEBootstrap.dll')) then
    begin
      ErrorMessage := 'Suborno update could not start. Your settings and learned words are safe; please run Setup again.';
      Log(ErrorMessage);
      Exit;
    end;
  end;

  { No Restart Manager shutdown of user applications: the old TSF DLL
    staying mapped in Explorer/text apps must not block the update.
    Only our own tray host is asked to quit (best-effort). }
  if AllowBootstrap then
    RequestInstalledHostQuitForUpgrade();

  if not UnregisterInstalledTsfServer(ErrorMessage, AllowBootstrap) then
  begin
    Log(ErrorMessage);
    { Unregistration may have partly succeeded before failing; on the
      upgrade path restore the previous registration so the old
      version keeps typing. Uninstall never restores. }
    if AllowBootstrap then
    begin
      if RestorePreviousTsfRegistration(RestoreAttempted) then
        ErrorMessage := ErrorMessage +
          ' The previous Suborno registration was restored, so the ' +
          'installed version keeps working.'
      else if RestoreAttempted then
        ErrorMessage := ErrorMessage +
          ' The previous registration could not be restored; run ' +
          'this Setup again to repair the installation.';
    end;
    Exit;
  end;

  { Rename the previous binaries aside instead of deleting the mapped
    DLL in place: open applications keep the old DLL in memory until
    they restart, new files take the original names now. }
  if not RenameInstalledBinariesForUpgrade(ErrorMessage) then
  begin
    Log(ErrorMessage);
    { The previous DLL is unregistered at this point; without this
      restore a failed rename would leave the old version installed
      but unable to type until Setup is re-run. }
    if AllowBootstrap then
    begin
      if RestorePreviousTsfRegistration(RestoreAttempted) then
        ErrorMessage := ErrorMessage +
          ' The previous Suborno registration was restored, so the ' +
          'installed version keeps working.'
      else if RestoreAttempted then
        ErrorMessage := ErrorMessage +
          ' The previous registration could not be restored; run ' +
          'this Setup again to repair the installation.';
    end;
    Exit;
  end;

  Result := True;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ErrorMessage: String;
begin
  Result := '';
  NeedsRestart := False;

  { Setup may need the embedded bootstrap when upgrading an older version that
    predates the installed helper. }
  if not PrepareExistingSubornoInstallation(ErrorMessage, True) then
  begin
    Result := ErrorMessage;
  end;
end;

{ Per-user auto-start removal runs in the native helper via
  ExecAsOriginalUser: the elevated uninstaller's HKCU is the admin
  account's hive under over-the-shoulder UAC, so removing the Run
  entry here would leave the original user's entry behind (and could
  remove a matching admin-account entry instead). The helper deletes
  the value only while it still points at this installation's host
  and verifies the deletion by readback; its exit code is checked. }
function RemoveCurrentUserAutoStartEntry(): Boolean;
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  Result := False;
  if not ResolveCleanupExecutable(False, CleanupExecutable) then
  begin
    Log('WARNING: Native cleanup helper is missing; the per-user ' +
        'auto-start Run entry was not removed.');
    Exit;
  end;
  ResultCode := -1;
  if ExecForOriginalUserContext(CleanupExecutable,
          '"' + ExpandConstant('{app}') + '" --remove-autostart',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
  begin
    Log('Per-user auto-start Run entry handled by the native helper.');
    Result := True;
  end
  else
    Log('WARNING: Native helper could not remove the per-user ' +
        'auto-start Run entry. Exit code: ' + IntToStr(ResultCode));
end;

{ Windows language indicator (ENG/বাং): optional, default OFF.
  Install never hides it. Only when the user ticks the Settings
  checkbox does the host apply the researched combination: legacy
  desktop language bar ON (SPI_SETSYSTEMLANGUAGEBAR with 1) while
  ShowStatus is Hidden (HKCU\Software\Microsoft\CTF\LangBar
  ShowStatus = 3; 0 = floating, 4 = docked), saving the previous
  values once under HKCU\Software\Suborno
  (PreviousLangBarShowStatus, PreviousLangBarShowStatusExisted as
  the saved-state marker, and PreviousLegacyLanguageBarEnabled) so
  unticking, or uninstall below, restores exactly what was there
  before. Whether the taskbar indicator itself disappears is an
  undocumented side effect, not a guarantee (PC proof required).
  SettingsStore reads and writes the same values; the opt-in choice
  is HideLanguageIndicatorOptIn. }
{ Hiding at install time is deliberately NOT done here or in
  --provision-input: this script runs elevated, so its HKCU writes
  would land on the admin account under over-the-shoulder UAC, and
  the choice is the user's opt-in, not an install default.
  --provision-input (original user) only persists the default-off
  choice and, on upgrade from hidden-by-default builds, restores
  the saved pre-Suborno state once. }

{ The indicator restore and the delete-all opt-in run at
  usPostUninstall, after Inno has removed the installed helper from
  (app). Stage a copy under (commonappdata) (machine-wide, executable
  by the original user) during InitializeUninstall, once every
  fail-closed uninstall step has passed, and delete the staged copy
  at the end of usPostUninstall. Without a staged or installed
  helper those per-user steps are skipped with a warning: falling
  back to elevated HKCU/AppData would touch the admin account under
  over-the-shoulder UAC, which is worse than keeping the state.

  Staging hardening: (commonappdata) lets standard users create
  files/folders (default ProgramData ACL grants BUILTIN\Users
  create-files/create-folders on subfolders), so a fixed staging
  path such as (commonappdata)\Suborno\...-uninstall.exe could be
  pre-created by another user who then owns the directory and could
  replace the staged helper before it runs as the original user.
  Instead each uninstall creates a fresh uniquely named staging
  directory with CreateDir, which fails when the name already
  exists: a pre-created or leftover directory is never trusted,
  reused, or overwritten, the next candidate name is tried. The
  new directory and the copied helper then get an explicit DACL
  via icacls (inheritance removed; Administrators/SYSTEM full,
  BUILTIN\Users read+execute only), so the original user can run
  the helper but no standard user can modify, delete, or replace
  it. Any staging or ACL failure deletes the partial copy and
  skips the per-user steps with a warning (fail-closed, never an
  elevated wrong-account fallback). }
var
  StagedCleanupExecutable: String;

{ Bounded delete with retry: a just-exited helper, antivirus scan, or
  shell thumbnail/indexer handle can hold the staged copy briefly.
  True only when the file is verified absent afterwards. }
function DeleteFileWithRetry(const Path: String): Boolean;
var
  Attempt: Integer;
begin
  Result := False;
  for Attempt := 1 to 20 do
  begin
    if not FileExists(Path) then
    begin
      Result := True;
      Exit;
    end;
    if DeleteFile(Path) and not FileExists(Path) then
    begin
      Result := True;
      Exit;
    end;
    Sleep(100);
  end;
  Result := not FileExists(Path);
end;

{ Best-effort removal of staged helpers left by a killed uninstaller
  or power loss, including the legacy fixed-name copy under
  (commonappdata)\Suborno. Only the exact staged-helper file name is
  deleted and RemoveDir only succeeds on an empty directory, so
  unrelated content is left untouched. A leftover that cannot be
  deleted stays inert: staging below never reuses an existing
  directory, so it can never be trusted or executed later.

  Junction/reparse guard: (commonappdata) lets standard users create
  entries, so a sweep-pattern name (or the legacy Suborno folder) can
  be a junction/symlink planted by another user. Without a check,
  DeleteFile('<pattern>\SubornoTsfCleanup-uninstall.exe') would
  follow it and delete that exact file name inside the junction
  target, elevated. TFindRec.Attributes carries the Win32
  dwFileAttributes of the entry itself, so only a real directory
  (FILE_ATTRIBUTE_DIRECTORY, $10) without FILE_ATTRIBUTE_REPARSE_POINT
  ($400) is entered; anything else is left untouched and logged.
  Residual: this is a check-then-delete, so swapping a checked
  directory for a junction in between (TOCTOU) is not excluded by
  the script API alone; the stale directories staging creates are
  ACL-hardened (Users read+execute), which limits who can swap one,
  and a handle-based no-follow delete would need the native helper. }
procedure SweepStaleStagedCleanupHelpers();
var
  FindRec: TFindRec;
  StaleDirectory: String;
begin
  if FindFirst(ExpandConstant('{commonappdata}\Suborno'), FindRec) then
  begin
    try
      if ((FindRec.Attributes and $10) <> 0) and
         ((FindRec.Attributes and $400) = 0) then
      begin
        if DeleteFile(ExpandConstant(
             '{commonappdata}\Suborno\SubornoTsfCleanup-uninstall.exe')) then
          Log('Removed legacy staged native cleanup helper leftover.');
        RemoveDir(ExpandConstant('{commonappdata}\Suborno'));
      end
      else
        Log('WARNING: Legacy staged-helper folder is a reparse ' +
            'point or not a directory; leaving it untouched: ' +
            ExpandConstant('{commonappdata}\Suborno'));
    finally
      FindClose(FindRec);
    end;
  end;
  if FindFirst(ExpandConstant(
       '{commonappdata}\SubornoTsfCleanup-uninstall-*'), FindRec) then
  begin
    try
      repeat
        if (FindRec.Name <> '.') and (FindRec.Name <> '..') then
        begin
          StaleDirectory :=
            ExpandConstant('{commonappdata}') + '\' + FindRec.Name;
          if ((FindRec.Attributes and $10) <> 0) and
             ((FindRec.Attributes and $400) = 0) then
          begin
            if DeleteFile(StaleDirectory +
                 '\SubornoTsfCleanup-uninstall.exe') then
              Log('Removed stale staged native cleanup helper: ' +
                  StaleDirectory);
            RemoveDir(StaleDirectory);
          end
          else
            Log('WARNING: Stale staged-helper entry is a reparse ' +
                'point or not a directory; leaving it untouched: ' +
                StaleDirectory);
        end;
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  end;
end;

{ Explicit DACL for the staging directory/helper via the documented
  icacls tool (numeric SIDs, so no localized account names):
  inheritance removed, Administrators (S-1-5-32-544) and SYSTEM
  (S-1-5-18) full, BUILTIN\Users (S-1-5-32-545) read+execute only.
  The original user can execute the helper; no standard user can
  modify, delete, or replace it. Failure fails staging closed. }
function HardenStagedCleanupAcl(const Path: String;
  const IsDirectory: Boolean): Boolean;
var
  ResultCode: Integer;
  Arguments: String;
begin
  if IsDirectory then
    Arguments := '"' + Path + '" /inheritance:r' +
      ' /grant:r *S-1-5-32-544:(OI)(CI)F' +
      ' *S-1-5-18:(OI)(CI)F *S-1-5-32-545:(OI)(CI)RX /Q'
  else
    Arguments := '"' + Path + '" /inheritance:r' +
      ' /grant:r *S-1-5-32-544:F *S-1-5-18:F' +
      ' *S-1-5-32-545:RX /Q';
  ResultCode := -1;
  Result := Exec(ExpandConstant('{sys}\icacls.exe'), Arguments, '',
              SW_HIDE, ewWaitUntilTerminated, ResultCode) and
            (ResultCode = 0);
  if not Result then
    Log('WARNING: Could not harden staged helper ACL for ' + Path +
        '. Exit code: ' + IntToStr(ResultCode));
end;

procedure StageCleanupExecutableForPostUninstall();
var
  SourceExecutable: String;
  StagingDirectory: String;
  StagedCandidate: String;
  Attempt: Integer;
begin
  if StagedCleanupExecutable <> '' then
    Exit;
  SourceExecutable := ExpandConstant('{app}\SubornoTsfCleanup.exe');
  if not FileExists(SourceExecutable) then
  begin
    Log('WARNING: Native cleanup helper is missing; post-uninstall ' +
        'per-user cleanup cannot be staged.');
    Exit;
  end;
  SweepStaleStagedCleanupHelpers();
  { Fresh unique staging directory per uninstall. CreateDir fails
    when the candidate already exists, so a directory pre-created
    by another user (who would own it and could replace the helper)
    or left by a killed uninstaller is never trusted or reused;
    the next candidate is tried instead. The timestamp+counter name
    only needs collision-freedom, which CreateDir and CopyFile
    FailIfExists enforce: guessing names can at most make staging
    fail closed (per-user steps skipped with a warning), never make
    an attacker copy run as the original user. }
  for Attempt := 1 to 100 do
  begin
    StagingDirectory := ExpandConstant('{commonappdata}') +
      '\SubornoTsfCleanup-uninstall-' +
      GetDateTimeString('yyyymmddhhnnss', '-', '-') + '-' +
      IntToStr(Attempt);
    if CreateDir(StagingDirectory) then
    begin
      StagedCandidate :=
        StagingDirectory + '\SubornoTsfCleanup-uninstall.exe';
      if HardenStagedCleanupAcl(StagingDirectory, True) and
         CopyFile(SourceExecutable, StagedCandidate, True) and
         HardenStagedCleanupAcl(StagedCandidate, False) then
      begin
        StagedCleanupExecutable := StagedCandidate;
        Log('Staged native cleanup helper for post-uninstall ' +
            'per-user cleanup: ' + StagedCleanupExecutable);
      end
      else
      begin
        { Partial copy or unhardened ACL: remove it and fail closed.
          The post-uninstall steps then warn and keep per-user state
          instead of running an untrusted copy or falling back to
          the elevated (possibly admin) account. }
        Log('WARNING: Could not stage the native cleanup helper ' +
            'for post-uninstall per-user cleanup.');
        DeleteFileWithRetry(StagedCandidate);
        RemoveDir(StagingDirectory);
      end;
      Exit;
    end;
  end;
  Log('WARNING: No free staging directory name for the native ' +
      'cleanup helper; post-uninstall per-user cleanup cannot be ' +
      'staged.');
end;

{ The staged copy is preferred over the (app) copy. It is the only
  post-uninstall helper with evidence behind it: copied during
  InitializeUninstall (before Inno removes (app)) into a fresh unique
  directory that no other user pre-created, with CopyFile
  FailIfExists and an explicit DACL (Administrators/SYSTEM full,
  Users read+execute) on both directory and file; any staging or ACL
  failure deletes it and leaves StagedCleanupExecutable empty. The
  staged copy is still a copy of the (app) helper, not a signature
  check. By usPostUninstall Inno should have removed the (app)
  helper, so one still present there is a locked leftover that
  failed removal, or a file placed after removal; the script has no
  ACL/identity evidence for it. It stays only as a fallback for when
  staging failed (exact (app) path, never a search): in a normal
  install (app) is the admin-owned Program Files directory
  (DefaultDirName=(autopf64), DisableDirPage=yes), with the /DIR=
  and previous user-writable-directory residuals documented in the
  Setup section, and that same (app) helper was already trusted elevated
  earlier in this uninstall. With neither copy the callers warn and
  skip the per-user step; there is no elevated wrong-account
  fallback. }
function ResolvePostUninstallCleanupExecutable(
  var CleanupExecutable: String): Boolean;
begin
  Result := False;
  if (StagedCleanupExecutable <> '') and
     FileExists(StagedCleanupExecutable) then
  begin
    CleanupExecutable := StagedCleanupExecutable;
    Result := True;
    Exit;
  end;
  CleanupExecutable := ExpandConstant('{app}\SubornoTsfCleanup.exe');
  if FileExists(CleanupExecutable) then
  begin
    Result := True;
    Exit;
  end;
  CleanupExecutable := '';
end;

procedure RemoveStagedCleanupExecutable();
begin
  if StagedCleanupExecutable = '' then
    Exit;
  if DeleteFileWithRetry(StagedCleanupExecutable) then
    Log('Removed staged native cleanup helper.')
  else
    { Residual: a copy that stays locked past the retry window (or a
      killed uninstaller / power loss) leaves the staged helper in
      its unique (commonappdata) staging directory. It is never
      trusted by a later uninstall: staging sweeps stale copies and
      CreateDir refuses to reuse any existing directory. }
    Log('WARNING: Could not remove staged native cleanup helper: ' +
        StagedCleanupExecutable);
  { RemoveDir only succeeds on an empty directory; the unique
    staging directory holds only the staged helper. }
  RemoveDir(ExtractFileDir(StagedCleanupExecutable));
  StagedCleanupExecutable := '';
end;

{ Runs on every uninstaller exit path, including an abort after
  staging but before usPostUninstall: the staged copy must not be
  left behind just because the uninstall did not complete. After a
  completed uninstall usPostUninstall already removed it and cleared
  the variable, so this is a no-op then. }
procedure DeinitializeUninstall();
begin
  RemoveStagedCleanupExecutable();
end;

{ Indicator restore runs in the native helper via ExecAsOriginalUser
  for the same over-the-shoulder UAC reason as the Run entry above:
  the saved PreviousLangBar* values and the LangBar ShowStatus value
  live in the original user's HKCU. The helper restores the legacy
  desktop bar and ShowStatus, verifies by readback, and drops the
  saved values only after a proven restore. }
procedure RestoreLanguageIndicator();
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  if not ResolvePostUninstallCleanupExecutable(CleanupExecutable) then
  begin
    Log('WARNING: Native cleanup helper is unavailable; the Windows ' +
        'language indicator state was not restored and the saved ' +
        'previous values were kept.');
    Exit;
  end;
  ResultCode := -1;
  if ExecForOriginalUserContext(CleanupExecutable,
          '"' + ExpandConstant('{app}') + '" --restore-indicator',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
    Log('Restored the Windows language indicator state saved before ' +
        'Suborno hid it (native helper, original user).')
  else
    Log('WARNING: Could not restore the Windows language indicator ' +
        'state; exit code ' + IntToStr(ResultCode) +
        '. The saved previous values were kept.');
end;

function StopInstalledSubornoApplication(var ErrorMessage: String): Boolean;
var
  ResultCode: Integer;
  AppExecutable: String;
begin
  Result := False;
  AppExecutable := ExpandConstant('{app}\{#MyAppExeName}');
  if not FileExists(AppExecutable) then
  begin
    Log('Suborno.exe is already absent; no application shutdown is needed.');
    Result := True;
    Exit;
  end;

  { --quit asks only Suborno's own tray host to close and waits up to the
    application's bounded shutdown timeout. It never shuts down Explorer,
    Terminal, or another TSF client. ExecAsOriginalUser: the tray host
    runs in the original (non-elevated) user's session, so the quit
    request must be issued with that user's credentials, not the
    elevated uninstaller's (over-the-shoulder UAC would otherwise
    target the wrong account/session). }
  if not ExecForOriginalUserContext(AppExecutable, '--quit', '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) then
  begin
    ErrorMessage := 'Windows could not start Suborno.exe --quit. Close Suborno manually and retry.';
    Log('ERROR: Could not launch Suborno.exe --quit before uninstall.');
    Exit;
  end;

  if ResultCode <> 0 then
  begin
    ErrorMessage := 'Suborno is still running and could not close cleanly. Save your work, close Suborno, then retry.';
    Log('ERROR: Suborno.exe --quit did not confirm a clean application shutdown. Exit code: ' + IntToStr(ResultCode));
    Exit;
  end;

  Log('Suborno application host closed cleanly through --quit.');
  Result := True;
end;

function RenameInstalledTsfDllsForUninstall(var ErrorMessage: String): Boolean;
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  Result := False;
  if not ResolveCleanupExecutable(False, CleanupExecutable) then
  begin
    ErrorMessage := 'Suborno native cleanup helper is missing, so the TSF DLL could not be renamed for removal. Repair or reinstall Suborno, then retry uninstall.';
    Exit;
  end;

  if not Exec(CleanupExecutable,
              '"' + ExpandConstant('{app}') + '" --rename-dlls-for-uninstall',
              '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or
     (ResultCode <> 0) then
  begin
    Log('ERROR: Native helper could not rename every Suborno TSF DLL for uninstall. Exit code: ' + IntToStr(ResultCode));
    ErrorMessage :=
      'Suborno removal could not finish. Your settings and learned ' +
      'words are safe; please run the uninstaller again.';
    Exit;
  end;

  Log('TSF DLL renamed to a unique name for removal; the original DLL name is free for reinstall without a restart.');
  Result := True;
end;

procedure RestoreDefaultInputMethodForUninstall();
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  if not ResolveCleanupExecutable(False, CleanupExecutable) then
  begin
    Log('WARNING: Native cleanup helper is missing; the default input ' +
        'method was not restored before uninstall.');
    Exit;
  end;
  { ExecAsOriginalUser: restoring the default input method is per-user
    state (HKCU captured configuration + the user's input list). Running
    the helper elevated would read/write the admin account's HKCU under
    over-the-shoulder UAC and leave the actual user's default pointing
    at the removed TIP. The helper itself clears the captured
    Previous*/Session*/InstallSessionActivationPending values in that
    same user context on success. }
  if ExecForOriginalUserContext(CleanupExecutable,
          '"' + ExpandConstant('{app}') + '" --restore-default-input',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
  begin
    { The configured marker must not survive either: a stale
      DefaultTipConfigured made every later reinstall respect the
      restored US default forever (fresh Notepad typed Roman). Delete
      it in the original user's HKCU via reg.exe; an absent value makes
      reg.exe return non-zero, which is not an error here. User
      settings under Software\Suborno are otherwise preserved. }
    ExecForOriginalUserContext(ExpandConstant('{sys}\reg.exe'),
      'delete "HKCU\Software\Suborno" /v DefaultTipConfigured /f',
      '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
    Log('Restored the previous default input method and disabled ' +
        'the Suborno TIP for uninstall.');
  end
  else
    Log('WARNING: Could not restore the default input method before ' +
        'uninstall; exit code ' + IntToStr(ResultCode) + '.');
end;

var
  DeleteAllUserData: Boolean;
  UninstallCancelledByUser: Boolean;
  UninstallForm: TSetupForm;
  UninstallDeleteCheck: TNewCheckBox;
  UninstallConfirmed: Boolean;

{ TSetupForm has no ModalResult property in Inno's Pascal Script
  (CI: Unknown identifier 'MODALRESULT'), so the pill buttons record
  the choice in a global and close the form; ShowModal then returns
  and AskDeleteAllUserData reads the global. }
procedure UninstallOkClick(Sender: TObject);
begin
  UninstallConfirmed := True;
  UninstallForm.Close();
end;

procedure UninstallCancelClick(Sender: TObject);
begin
  UninstallConfirmed := False;
  UninstallForm.Close();
end;

{ Owner decision 2026-12-23: uninstall keeps settings and learned words
  by default. Only an explicit opt-in (the "delete all data" prompt, or
  /DELETEALLDATA=1 for silent uninstall) removes HKCU\Software\Suborno
  and the per-user Suborno data folders. Program files, the DLL and the
  TSF profile are always removed and English is restored. }
function AskDeleteAllUserData(): Boolean;
var
  I: Integer;
  CardPanel: TPanel;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/DELETEALLDATA=1') = 0 then
    begin
      Result := True;
      Exit;
    end;
  if UninstallSilent then
    Exit;
  { Screen 6 (reference): rounded card, delete-all checkbox (left
    unchecked by default -- settings and learned words stay unless
    the user ticks it), pill Cancel / Uninstall buttons. Cancel
    aborts the whole uninstall; nothing is removed. }
  UninstallForm := CreateCustomForm(ScaleX(440), ScaleY(356), False, False);
  try
    UninstallForm.Caption := 'সুবর্ণ আনইনস্টল';
    UninstallForm.Color := $F7FAF7;
    UninstallForm.Font.Name := 'Segoe UI';
    UninstallForm.Font.Size := 10;
    MakeIconCircle(UninstallForm, ScaleX(220), ScaleY(10), ScaleY(40),
      $4E6A00, $FFFFFF, 'স', 16);
    with TLabel.Create(UninstallForm) do
    begin
      Parent := UninstallForm;
      Left := ScaleX(24);
      Top := ScaleY(58);
      Width := ScaleX(392);
      Height := ScaleY(32);
      AutoSize := False;
      Alignment := taCenter;
      Caption := 'সুবর্ণ মুছে ফেলবেন?';
      Font.Size := 15;
      Font.Style := [fsBold];
      Font.Color := $4E6A00;
    end;
    with TLabel.Create(UninstallForm) do
    begin
      Parent := UninstallForm;
      Left := ScaleX(24);
      Top := ScaleY(94);
      Width := ScaleX(392);
      Height := ScaleY(44);
      AutoSize := False;
      WordWrap := True;
      Alignment := taCenter;
      Caption := 'সুবর্ণ বাংলা কীবোর্ড আনইনস্টল করা হবে।' + Chr(13) + Chr(10) +
        'আপনার লেখা বন্ধ হয়ে যাবে। Restart লাগবে না।';
    end;
    CardPanel := TPanel.Create(UninstallForm);
    CardPanel.Parent := UninstallForm;
    MakeIconCircle(UninstallForm, ScaleX(220), ScaleY(140), ScaleY(44),
      $E2F2DF, $4E6A00, '🗑', 16);
    CardPanel.Left := ScaleX(24);
    CardPanel.Top := ScaleY(192);
    CardPanel.Width := ScaleX(392);
    CardPanel.Height := ScaleY(96);
    CardPanel.Color := $E9F6EC;
    CardPanel.ParentBackground := False;
    CardPanel.BevelOuter := bvNone;
    CardPanel.Caption := '';
    ApplyRoundedCorners(CardPanel, ScaleY(18));
    UninstallDeleteCheck := TNewCheckBox.Create(UninstallForm);
    UninstallDeleteCheck.Parent := UninstallForm;
    UninstallDeleteCheck.Left := ScaleX(44);
    UninstallDeleteCheck.Top := ScaleY(208);
    UninstallDeleteCheck.Width := ScaleX(352);
    UninstallDeleteCheck.Height := ScaleY(44);
    UninstallDeleteCheck.Caption :=
      'আমার সেটিংস ও ব্যক্তিগত শব্দভাণ্ডার মুছে ফেলুন' + Chr(13) + Chr(10) +
      '(না চাইলে টিকছাড়া খালি রাখুন)';
    UninstallDeleteCheck.Checked := False;
    with TLabel.Create(UninstallForm) do
    begin
      Parent := UninstallForm;
      Left := ScaleX(44);
      Top := ScaleY(256);
      Width := ScaleX(352);
      Height := ScaleY(24);
      AutoSize := False;
      Caption := '♥  যেকোনো সময় আবার ইনস্টল করতে পারবেন।';
      Font.Color := $4E6A00;
    end;
    MakePill(UninstallForm, ScaleX(24), ScaleY(300), ScaleX(150),
      'বাতিল করুন', $E6EDE8, $1C3020, @UninstallCancelClick,
      PillCancelLabel);
    MakePill(UninstallForm, ScaleX(266), ScaleY(300), ScaleX(150),
      'আনইনস্টল করুন', $437A0B, $FFFFFF, @UninstallOkClick,
      PillNextLabel);
    UninstallConfirmed := False;
    UninstallForm.ShowModal();
    if UninstallConfirmed then
      Result := UninstallDeleteCheck.Checked
    else
      UninstallCancelledByUser := True;
  finally
    UninstallForm.Free();
  end;
end;

{ Delete-all runs in the native helper via ExecAsOriginalUser: the
  elevated uninstaller's HKCU/(userappdata)/(localappdata) belong to
  the admin account under over-the-shoulder UAC, so deleting here
  would delete that account's Suborno data and keep the original
  user's. The helper resolves the original user's Roaming/Local
  AppData itself, deletes only the Suborno folders (never following
  a junction/symlink out of them) and HKCU\Software\Suborno, and
  verifies each removal; its exit code is checked. There is no
  elevated fallback: if the helper is unavailable the data is kept
  and the warning says so. Default uninstall never calls this. }
procedure DeleteAllUserDataNow();
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  if not ResolvePostUninstallCleanupExecutable(CleanupExecutable) then
  begin
    Log('WARNING: Native cleanup helper is unavailable; per-user ' +
        'Suborno data was NOT deleted (delete-all-data opt-in).');
    Exit;
  end;
  ResultCode := -1;
  if ExecForOriginalUserContext(CleanupExecutable,
          '"' + ExpandConstant('{app}') + '" --delete-user-data',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
    Log('Deleted per-user Suborno data (delete-all-data opt-in, ' +
        'native helper, original user).')
  else
    Log('WARNING: Native helper could not fully delete per-user ' +
        'Suborno data (delete-all-data opt-in). Exit code: ' +
        IntToStr(ResultCode));
end;

function InitializeUninstall(): Boolean;
var
  ErrorMessage: String;
begin
  Result := False;
  DeleteAllUserData := AskDeleteAllUserData();
  if UninstallCancelledByUser then
    Exit;

{ Unregister the TSF service before the installer removes files, then let
    the native helper rename the DLL to a unique name and delete/queue that
    name, so the original name is free and reinstall needs no restart. The
    DLL can remain mapped in Windows shell/text clients until those processes
    exit. Do not force-close Explorer, Terminal, or other applications. }
  if not StopInstalledSubornoApplication(ErrorMessage) then
  begin
    if not UninstallSilent then
      MsgBox(ErrorMessage + ' No Suborno files or registrations were removed.', mbError, MB_OK);
    Exit;
  end;

  { Restore the default input method before unregistering: while installed,
    Suborno is the user's default input method, and uninstall must not leave
    that default pointing at a removed text service. The helper disables
    the Suborno TIP and sets the US layout (0x0409) back as default. If the
    uninstall is aborted later, the app re-asserts Suborno as default on
    its next startup. Failure is logged, not fatal: blocking uninstall
    would leave the whole product installed over a default-pointer issue. }
  RestoreDefaultInputMethodForUninstall();

  if not UnregisterInstalledTsfServer(ErrorMessage, False) then
  begin
    Log(ErrorMessage);
    if not UninstallSilent then
      MsgBox(ErrorMessage + ' No Suborno program files were removed.', mbError, MB_OK);
    Exit;
  end;

  if not RenameInstalledTsfDllsForUninstall(ErrorMessage) then
  begin
    Log(ErrorMessage);
    if not UninstallSilent then
      MsgBox(ErrorMessage, mbError, MB_OK);
    Exit;
  end;

  { Every fail-closed step above has passed; stage the helper copy
    the usPostUninstall per-user steps need after (app) is removed. }
  StageCleanupExecutableForPostUninstall();

  if not RemoveCurrentUserAutoStartEntry() then
  begin
    { Startup cleanup is best-effort: it must not leave the TSF component
      registered or block removal of the already-unregistered application. }
    Log('WARNING: Suborno uninstallation will continue; remove the matching Run value manually if it remains.');
  end;

  Result := True;
end;

procedure SweepRenamedTsfDllLeftoversIn(const Directory: String);
var
  FindRec: TFindRec;
  LeftoverPath: String;
  Attempt: Integer;
  Remaining: Boolean;
begin
  { Final sweep after all program files are gone: a renamed leftover whose
    mapping process has since released the handle can be deleted right now
    instead of waiting for the queued restart deletion. Anything still
    mapped stays under its unique queued name, which is safe by design.
    The helper moves leftovers to %TEMP% (or beside the install directory
    when %TEMP% is on another volume), so sweep those places too. }
  if Directory = '' then
    Exit;
  for Attempt := 1 to 20 do
  begin
    Remaining := False;
    if FindFirst(AddBackslash(Directory) + 'Suborno*.dll.delete-*', FindRec) then
    begin
      try
        repeat
          LeftoverPath := AddBackslash(Directory) + FindRec.Name;
          if DeleteFile(LeftoverPath) then
            Log('Removed renamed Suborno TSF DLL leftover immediately: ' + LeftoverPath)
          else
            Remaining := True;
        until not FindNext(FindRec);
      finally
        FindClose(FindRec);
      end;
    end;
    if not Remaining then
      Exit;
    Sleep(100);
  end;
end;

procedure LogRemainingInstallEntries;
var
  FindRec: TFindRec;
begin
  { Diagnostic only: name anything left in the install directory after
    uninstall so a cleanup regression is identifiable from the log alone. }
  if FindFirst(ExpandConstant('{app}\*'), FindRec) then
  begin
    try
      repeat
        if (FindRec.Name <> '.') and (FindRec.Name <> '..') then
          Log('Remaining in install directory after uninstall: ' + FindRec.Name);
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  end;
end;

{ The .sbd claim decision runs in the native helper as the original
  user: this elevated script's HKCU is the admin account under
  over-the-shoulder UAC, so reading UserChoice here would decide from
  the wrong user's choice and could override the real user's foreign
  association. The helper claims the per-user default only when no
  foreign UserChoice / per-user Classes / machine Classes association
  exists, and fails closed on an unreadable value. A claim failure is
  a warning, not an install failure: the ProgId/Open-with choice is
  registered either way and Bangla typing does not depend on it. }
procedure ClaimSbdAssociationForOriginalUser();
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  CleanupExecutable := ExpandConstant('{app}\SubornoTsfCleanup.exe');
  if not FileExists(CleanupExecutable) then
  begin
    Log('WARNING: Native cleanup helper is missing; the .sbd ' +
        'association was not claimed for the original user.');
    Exit;
  end;
  ResultCode := -1;
  if ExecForOriginalUserContext(CleanupExecutable,
          '"' + ExpandConstant('{app}') +
          '" --claim-sbd-association-if-unclaimed',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
    Log('.sbd association decided in the original user context ' +
        '(native helper).')
  else
    Log('WARNING: Could not decide the .sbd association in the ' +
        'original user context; exit code ' + IntToStr(ResultCode) +
        '. The existing association was left untouched.');
end;

{ Per-user .sbd default removal also runs in the native helper as the
  original user (staged copy at usPostUninstall): it removes
  HKCU\Software\Classes\.sbd only while it still points at our
  ProgId, preserves a foreign per-user default, and never touches
  UserChoice. No elevated fallback. }
procedure RemoveSbdAssociationForOriginalUser();
var
  ResultCode: Integer;
  CleanupExecutable: String;
begin
  if not ResolvePostUninstallCleanupExecutable(CleanupExecutable) then
  begin
    Log('WARNING: Native cleanup helper is unavailable; the per-user ' +
        '.sbd association was not removed.');
    Exit;
  end;
  ResultCode := -1;
  if ExecForOriginalUserContext(CleanupExecutable,
          '"' + ExpandConstant('{app}') +
          '" --remove-sbd-association-if-ours',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
    Log('Per-user .sbd association handled by the native helper.')
  else
    Log('WARNING: Could not remove the per-user .sbd association; ' +
        'exit code ' + IntToStr(ResultCode) + '.');
end;

procedure RemoveSbdAssociationIfOurs;
var
  ExistingProgId: String;
begin
  { Legacy machine-wide claim from older installers only: read and
    delete HKLM\Software\Classes\.sbd directly, never the merged
    HKCR view (whose HKCU half is the admin account under
    over-the-shoulder UAC). Remove only while it still points at our
    ProgId; a foreign machine association survives uninstall
    untouched. The ProgId key and OpenWithProgids value are removed
    by the Registry section uninsdelete flags, and the per-user
    default is removed separately as the original user above. }
  if RegQueryStringValue(HKLM64, 'Software\Classes\.sbd', '',
       ExistingProgId) and
     (ExistingProgId = 'Suborno.BinaryDictionary') then
  begin
    RegDeleteValue(HKLM64, 'Software\Classes\.sbd', '');
    Log('Removed legacy machine .sbd default association ' +
        '(it was Suborno''s).');
  end
  else
    Log('Machine .sbd default is not Suborno''s; leaving it untouched.');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  PendingOperations: String;
begin
  if CurUninstallStep = usUninstall then
    RemoveSbdAssociationIfOurs;
  if CurUninstallStep <> usPostUninstall then
    Exit;

  { Only after a completed uninstall: an aborted uninstall leaves
    Suborno installed with the indicator choice still applied. }
  RestoreLanguageIndicator();
  RemoveSbdAssociationForOriginalUser();
  if DeleteAllUserData then
    DeleteAllUserDataNow()
  else
    Log('Keeping Suborno settings and learned words for reinstall.');
  RemoveStagedCleanupExecutable();

  SweepRenamedTsfDllLeftoversIn(ExpandConstant('{app}'));
  SweepRenamedTsfDllLeftoversIn(ExpandConstant('{%TEMP}'));
  SweepRenamedTsfDllLeftoversIn(ExtractFileDir(ExpandConstant('{app}')));
  LogRemainingInstallEntries;

  { BUG-020/028 policy: the helper already renamed the DLL to a unique
    *.dll.delete-<random> name before file removal. If that unique name is
    queued for deletion at the next restart, nothing is required from the
    user: the original name is free, so Suborno can be reinstalled right
    away without restarting, and the queued entry can only ever delete the
    renamed leftover. Log it for diagnostics; show no warning. }
  if RegQueryMultiStringValue(
    HKLM64,
    'SYSTEM\CurrentControlSet\Control\Session Manager',
    'PendingFileRenameOperations',
    PendingOperations) and
     (Pos('.dll.delete-', Lowercase(PendingOperations)) > 0) then
    Log('A renamed Suborno TSF DLL leftover is queued for deletion at the next Windows restart. Reinstalling before that restart is safe.');
end;

var
  { Set when TSF registration or per-user input provisioning failed after
    files were copied. Gates the postinstall [Run] entries (Check:
    ProvisioningSucceeded) and the Setup exit code
    (GetCustomSetupExitCode), so a broken install is never reported as
    success to the user, CI, or a deployment script. }
  InstallProvisioningFailed: Boolean;

function ProvisioningSucceeded(): Boolean;
begin
  Result := not InstallProvisioningFailed;
end;

function GetCustomSetupExitCode(): Integer;
begin
  if InstallProvisioningFailed then
    Result := 10
  else
    Result := 0;
end;

{ Per-user input provisioning on EVERY install, including /VERYSILENT:
  no postinstall checkbox and no skipifsilent barrier. Runs as the
  original user (ExecAsOriginalUser) so enable/default/language state
  lands in that user's HKCU/input configuration, never the elevated
  admin account under over-the-shoulder UAC. --provision-input enables
  the profile, InstallLayoutOrTip/SetDefaultLayoutOrTip, switches the
  current language to 0x0845, ActivateProfile-verifies, persists the
  optional indicator choice (default off; upgrade restores the saved
  pre-Suborno state once) in the user context, then exits non-zero
  on any failure; that exit code is checked here because [Run] entries
  ignore exit codes. If Setup itself was started already elevated
  ("Run as administrator") there is no original user to return to and
  this provisioning lands on that admin account; the first-run
  self-provision in the host closes that case: on user-context host
  startup, missing per-user evidence (DefaultTipConfigured generation
  marker absent/stale, or the profile not enabled for this user)
  runs the same provision path in-process, attempt-capped per
  generation, with deliberate English respected (enable-only). The
  .sbd claim below has the same Run-as-administrator residual: it
  then decides for the admin account, and the real user keeps the
  ProgId/Open-with choice until a later original-user install claims
  it. Both cases still need CI/PC proof with Setup launched already
  elevated; source wiring alone is not that proof. }
function ProvisionInputForOriginalUser(): Boolean;
var
  ResultCode: Integer;
begin
  Result := False;
  if not ExecForOriginalUserContext(ExpandConstant('{app}\{#MyAppExeName}'),
       '--provision-input', ExpandConstant('{app}'), SW_HIDE,
       ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
  begin
    Log('ERROR: --provision-input failed. Exit code: ' + IntToStr(ResultCode));
    Exit;
  end;

  { Re-arm the one install-moment session activation on EVERY install,
    including a same-version reinstall. The version-generation marker
    alone proved nothing about other app threads (real PC: marker
    consumed, default verified, mode on, yet Explorer rename typed
    Roman and no later setup retried). The first user-context
    Suborno.exe startup consumes this request once; ordinary startups
    without it respect a later Win+Space choice. Written via reg.exe as
    the original user: an elevated RegWriteDWordValue(HKCU...) here
    would arm the admin account instead under over-the-shoulder UAC. }
  if not ExecForOriginalUserContext(ExpandConstant('{sys}\reg.exe'),
       'add "HKCU\Software\Suborno" /v InstallSessionActivationPending ' +
       '/t REG_DWORD /d 1 /f', '', SW_HIDE, ewWaitUntilTerminated,
       ResultCode) or (ResultCode <> 0) then
  begin
    Log('ERROR: Could not arm install-moment session activation. ' +
        'Exit code: ' + IntToStr(ResultCode));
    Exit;
  end;

  Log('Provisioned Bangla input for the original user and armed ' +
      'install-moment session activation.');
  Result := True;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
  DllPath: String;
begin
  if CurStep = ssPostInstall then
  begin
    DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
    if not VerifyTsfRegistration(False) then
    begin
      Log('Running explicit 64-bit regsvr32 registration for {#MyTsfDllName}...');
      if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
                  '/s "' + DllPath + '"', '', SW_HIDE,
                  ewWaitUntilTerminated, ResultCode) or
         (ResultCode <> 0) or (not VerifyTsfRegistration(True)) then
      begin
        RollbackRegistration();
        { Abort() here does not reliably exit Setup from
          CurStepChanged(ssPostInstall) in GUI mode, so record the
          failure instead: no postinstall launch, a clear error, and a
          non-zero Setup exit code. Files remain installed so re-running
          Setup (repair/reinstall) is the retry path. }
        InstallProvisioningFailed := True;
        Log('ERROR: TSF registration could not be verified; partial ' +
            'registration rolled back. Setup will report failure.');
        if not WizardSilent() then
          MsgBox('Suborno IME could not register its Bangla keyboard ' +
                 'service with Windows, so installation has NOT ' +
                 'succeeded. Please run this Setup again to retry; ' +
                 'if it keeps failing, uninstall Suborno and then ' +
                 'install it again.', mbError, MB_OK);
        Exit;
      end;
    end;
    Log('Verified COM CLSID and TSF LanguageProfile registration for {#MyTsfDllName}.');

    if not ProvisionInputForOriginalUser() then
    begin
      InstallProvisioningFailed := True;
      Log('ERROR: Bangla input provisioning failed; Setup will report ' +
          'failure instead of success.');
      if not WizardSilent() then
        MsgBox('Suborno files were installed, but Bangla typing could ' +
               'not be turned on for your account, so installation has ' +
               'NOT succeeded. Please run this Setup again to retry; ' +
               'if it keeps failing, uninstall Suborno and then ' +
               'install it again.', mbError, MB_OK);
      Exit;
    end;
    { .sbd default claim, decided as the original user (never from
      this elevated script's HKCU/UserChoice). Warning-only inside. }
    ClaimSbdAssociationForOriginalUser();
  end;
end;

{ Uninstall removes application files and TSF registration; user data is kept unless the delete-all-data opt-in was chosen. }
