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
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=admin
; The native helper releases every Suborno TSF DLL user before unregistering or deleting it.
; Setup never force-closes applications or initiates an automatic reboot.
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

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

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
Name: "{group}\Suborno IME"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Suborno Settings"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--settings"
Name: "{group}\Suborno On-Screen Keyboard"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--osk"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Suborno IME"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon


[Run]
; Input provisioning runs on EVERY install, including /VERYSILENT: no
; postinstall checkbox and no skipifsilent barrier, and
; runasoriginaluser so enable/default/language state lands in the
; original user's HKCU/input configuration, never the elevated admin
; account. It waits for --provision-input to finish (enable + always
; InstallLayoutOrTip/SetDefaultLayoutOrTip + ChangeCurrentLanguage
; 0x0845 + ActivateProfile verify, then exit; no Top Bar host). This
; entry runs after ssPostInstall TSF registration. The interactive
; launch below keeps its postinstall/skipifsilent behaviour.
Filename: "{app}\{#MyAppExeName}"; Parameters: "--provision-input"; StatusMsg: "Provisioning Bangla input..."; Flags: waituntilterminated runasoriginaluser
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Suborno"; Flags: nowait postinstall skipifsilent runasoriginaluser
Filename: "{app}\docs\KEYBOARD_LAYOUTS.md"; Description: "Visit Documentation"; Flags: nowait postinstall shellexec skipifsilent unchecked

[Registry]
; .sbd file association: Explorer shows "Suborno Binary Dictionary"
; with the Suborno icon instead of an unknown blank type. The
; extension is shared with unrelated software (Thunderbird mail
; folders, DNASTAR SeqBuilder, Superbase, discontinued Microsoft
; Office Accounting), so the ProgId is always registered (it only
; adds an "Open with" choice) but the .sbd default is claimed ONLY
; when nothing else owns it -- see ShouldClaimSbdExtension below.
; Double-click verifies/describes the file; it never executes or
; edits the dictionary. Uninstall removes the ProgId, and removes
; the .sbd default only while it still points at our ProgId
; (RemoveSbdAssociationIfOurs), preserving any later user choice.
Root: HKCR; Subkey: "Suborno.BinaryDictionary"; ValueType: string; ValueName: ""; ValueData: "Suborno Binary Dictionary"; Flags: uninsdeletekey
Root: HKCR; Subkey: "Suborno.BinaryDictionary\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"
Root: HKCR; Subkey: "Suborno.BinaryDictionary\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" --verify-dictionary ""%1"""
Root: HKCR; Subkey: ".sbd\OpenWithProgids"; ValueType: string; ValueName: "Suborno.BinaryDictionary"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCR; Subkey: ".sbd"; ValueType: string; ValueName: ""; ValueData: "Suborno.BinaryDictionary"; Check: ShouldClaimSbdExtension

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
  CleanupExecutable := ExpandConstant('{app}\SubornoTsfCleanup.exe');
  if FileExists(CleanupExecutable) then
  begin
    Result := True;
    Exit;
  end;

  if not AllowBootstrap then
  begin
    Log('ERROR: Installed native TSF cleanup helper is missing during uninstall: ' + CleanupExecutable);
    Exit;
  end;

  { Old installations do not contain the newly installed helper yet. Setup
    uses this embedded bootstrap only for the upgrade/fresh-install preflight.
    The current helper is copied into the application folder before setup completes; the
    uninstaller always runs that installed copy and never extracts a temp file. }
  ExtractTemporaryFile('SubornoTsfCleanupBootstrap.exe');
  CleanupExecutable := ExpandConstant('{tmp}\SubornoTsfCleanupBootstrap.exe');
  if not FileExists(CleanupExecutable) then
  begin
    Log('ERROR: Embedded native TSF cleanup bootstrap could not be extracted.');
    Exit;
  end;
  Result := True;
end;

function DeleteInstalledTsfDlls(AllowBootstrap: Boolean): Boolean;
var
  ResultCode: Integer;
  CleanupExecutable: String;
  CleanupArguments: String;
begin
  Result := False;
  if not ResolveCleanupExecutable(AllowBootstrap, CleanupExecutable) then
    Exit;
  CleanupArguments := '"' + ExpandConstant('{app}') + '" --delete-dlls';

  if not Exec(CleanupExecutable, CleanupArguments, '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
  begin
    Log('ERROR: Native helper could not immediately remove every Suborno TSF DLL. Exit code: ' + IntToStr(ResultCode));
    Exit;
  end;

  Log('Removed Suborno TSF DLL immediately; native helper verified that no Suborno TSF DLL remains.');
  Result := True;
end;

function CloseSubornoTsfUsers(var ErrorMessage: String; Silent: Boolean;
  AllowBootstrap: Boolean): Boolean;
var
  ResultCode: Integer;
  CleanupExecutable: String;
  CleanupArguments: String;
begin
  Result := False;
  if not ResolveCleanupExecutable(AllowBootstrap, CleanupExecutable) then
  begin
    ErrorMessage := 'Suborno native cleanup helper is missing. Repair or reinstall Suborno, then retry.';
    Exit;
  end;
  CleanupArguments := '"' + ExpandConstant('{app}') + '"';
  if Silent then
    CleanupArguments := CleanupArguments + ' --silent';

  if not Exec(CleanupExecutable, CleanupArguments, '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
  begin
    Log('Restart Manager could not release every Suborno TSF DLL. Exit code: ' + IntToStr(ResultCode));
    ErrorMessage :=
      'Suborno is still being used by one or more applications. Save your work and close those applications, then retry. ' +
      'No Suborno files or registrations have been removed.';
    Exit;
  end;

  Result := True;
end;

function UnregisterInstalledTsfServer(var ErrorMessage: String;
  AllowBootstrap: Boolean): Boolean;
var
  ResultCode: Integer;
  DllPath: String;
  PreviousDllPath: String;
begin
  Result := False;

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
    PreviousDllPath := '';
    if RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32',
                           '', PreviousDllPath) then
    begin
      DllPath := PreviousDllPath;
      if not FileExists(DllPath) then
      begin
        ErrorMessage := 'The Suborno TSF registration points to a missing DLL: ' + DllPath;
        Exit;
      end;
    end
    else
      DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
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

function PrepareExistingSubornoInstallation(var ErrorMessage: String;
  Silent: Boolean; AllowBootstrap: Boolean): Boolean;
begin
  Result := False;

  { Restart Manager covers Suborno.exe and all SubornoIME.dll /
    legacy SubornoTSF*.dll files. Silent
    mode never sends shutdown messages and fails closed if a target is in use. }
  if not CloseSubornoTsfUsers(ErrorMessage, Silent, AllowBootstrap) then
  begin
    Log(ErrorMessage);
    Exit;
  end;

  if not UnregisterInstalledTsfServer(ErrorMessage, AllowBootstrap) then
  begin
    Log(ErrorMessage);
    Exit;
  end;

  { In-place upgrades fail closed when the old TSF DLL is still mapped. The
    rename-then-delete policy applies to explicit uninstall only; an upgrade
    must not continue while an old COM server binary remains loaded. }
  if not DeleteInstalledTsfDlls(AllowBootstrap) then
  begin
    ErrorMessage := 'Windows could not immediately delete every Suborno TSF DLL. Close text applications and retry.';
    Log(ErrorMessage);
    Exit;
  end;

  Result := True;
end;

{ Defense layer for installs made by older versions (BUG-028): an old
  uninstall could queue the original DLL name itself in
  PendingFileRenameOperations. If that entry still exists, installing now
  would place a new registered DLL at the queued path and Windows would
  delete it at the next restart. Fail closed (detail in log only); new
  uninstalls rename to a unique name first, so they never create this entry.
  Only an exact path match with an empty destination (delete) blocks setup;
  every other pending entry is ignored. }
function HasPendingDeleteForTsfDll(): Boolean;
var
  PendingOperations, Remaining, SourcePath, DestinationPath: String;
  SeparatorPosition: Integer;
  TargetPath: String;
begin
  Result := False;
  TargetPath := Lowercase(ExpandConstant('{app}\{#MyTsfDllName}'));
  if not RegQueryMultiStringValue(
    HKLM64,
    'SYSTEM\CurrentControlSet\Control\Session Manager',
    'PendingFileRenameOperations',
    PendingOperations) then
    Exit;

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

    { Strip the NT path prefix (\??\) Session Manager stores. }
    if Copy(SourcePath, 1, 4) = '\??\' then
      Delete(SourcePath, 1, 4);

    if (DestinationPath = '') and
       (CompareText(SourcePath, TargetPath) = 0) then
    begin
      Result := True;
      Exit;
    end;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ErrorMessage: String;
begin
  Result := '';
  NeedsRestart := False;

  if HasPendingDeleteForTsfDll() then
  begin
    { Detail goes to the log only; the user sees a plain retry message with
      no restart wording (product UX requirement). }
    Log('A previous Suborno uninstall left a Windows restart-delete entry for ' +
      '{#MyTsfDllName} (from an older version). Installation is blocked until ' +
      'that pending entry clears so the new DLL is not deleted later. ' +
      'No files or registrations have been changed.');
    Result :=
      'A previous Suborno removal is still finishing. Please try installing ' +
      'again later. No files or registrations have been changed.';
    Exit;
  end;

  { Setup may need the embedded bootstrap when upgrading an older version that
    predates the installed helper. }
  if not PrepareExistingSubornoInstallation(ErrorMessage, WizardSilent(), True) then
  begin
    Result := ErrorMessage;
  end;
end;

function RemoveCurrentUserAutoStartEntry(): Boolean;
var
  ExistingCommand: String;
  ExpectedCommand: String;
begin
  Result := True;
  if not RegQueryStringValue(
    HKCU64,
    'Software\Microsoft\Windows\CurrentVersion\Run',
    'SubornoIME',
    ExistingCommand) then
  begin
    Log('No current-user Suborno auto-start Run entry exists.');
    Exit;
  end;

  ExpectedCommand := '"' + ExpandConstant('{app}\{#MyAppExeName}') + '" --tray';
  if CompareText(ExistingCommand, ExpectedCommand) <> 0 then
  begin
    { Never delete a value that points to a different installation or command. }
    Log('Preserving SubornoIME Run value because it does not match the uninstall path: ' + ExistingCommand);
    Exit;
  end;

  if RegDeleteValue(
    HKCU64,
    'Software\Microsoft\Windows\CurrentVersion\Run',
    'SubornoIME') then
  begin
    Log('Removed current-user Suborno auto-start Run entry.');
  end
  else
  begin
    Log('WARNING: Could not remove current-user Suborno auto-start Run entry.');
    Result := False;
  end;
end;

{ Windows language indicator (ENG): hidden by default from install.
  While hiding is active the legacy desktop language bar is forced OFF
  (SPI_SETSYSTEMLANGUAGEBAR with 0; per Microsoft this API has no effect
  on the modern Input Switcher, so enabling it never removed ENG, it
  only added a visible desktop bar on a real PC) and ShowStatus is
  Hidden (HKCU\Software\Microsoft\CTF\LangBar ShowStatus
  = 3; 0 = floating, 4 = docked). The previous values are saved once
  under HKCU\Software\Suborno (PreviousLangBarShowStatus,
  PreviousLangBarShowStatusExisted as the saved-state marker, and
  PreviousLegacyLanguageBarEnabled) so uninstall, or turning the Settings
  checkbox off, restores exactly what was there before. SettingsStore
  reads and writes the same values. }
const
  SPI_GETSYSTEMLANGUAGEBAR = $1050;
  SPI_SETSYSTEMLANGUAGEBAR = $1051;
  SPIF_UPDATEINIFILE = $0001;
  SPIF_SENDCHANGE = $0002;
  LANGBAR_SHOWSTATUS_HIDDEN = 3;

function SystemParametersInfoW(uiAction: Cardinal; uiParam: Cardinal;
  var pvParam: Cardinal; fWinIni: Cardinal): Boolean;
  external 'SystemParametersInfoW@user32.dll stdcall';
{ SPI_SETSYSTEMLANGUAGEBAR takes the BOOL cast to PVOID by value
  (Microsoft: "Set pvParam to TRUE/FALSE"), not a pointer: passing the
  variable address is nonzero and always enables the legacy bar. }
function SystemParametersInfoSetW(uiAction: Cardinal; uiParam: Cardinal;
  pvParam: Cardinal; fWinIni: Cardinal): Boolean;
  external 'SystemParametersInfoW@user32.dll stdcall';

procedure ApplyHiddenLanguageIndicator();
var
  HideSetting: Cardinal;
  PreviousShowStatus: Cardinal;
  PreviousShowStatusExisted: Cardinal;
  LegacyEnabled: Cardinal;
begin
  { An explicit Settings opt-out survives upgrades; a fresh install has
    no value yet and gets the hidden default. }
  if RegQueryDWordValue(HKCU64, 'Software\Suborno', 'HideLanguageIndicator',
       HideSetting) and (HideSetting = 0) then
  begin
    Log('Keeping the Windows language indicator visible: the user turned ' +
        'HideLanguageIndicator off in Settings.');
    Exit;
  end;

  if not RegValueExists(HKCU64, 'Software\Suborno',
       'PreviousLangBarShowStatusExisted') then
  begin
    if RegQueryDWordValue(HKCU64, 'Software\Microsoft\CTF\LangBar',
         'ShowStatus', PreviousShowStatus) then
      PreviousShowStatusExisted := 1
    else
    begin
      PreviousShowStatus := 0;
      PreviousShowStatusExisted := 0;
    end;
    LegacyEnabled := 0;
    if not SystemParametersInfoW(SPI_GETSYSTEMLANGUAGEBAR, 0, LegacyEnabled, 0) then
    begin
      Log('WARNING: Could not read the Windows language bar state; the ' +
          'language indicator was left unchanged.');
      Exit;
    end;
    { The Existed flag goes last: its presence marks a complete saved
      state and is never overwritten, so upgrades keep the original
      pre-Suborno values. }
    if not RegWriteDWordValue(HKCU64, 'Software\Suborno',
         'PreviousLangBarShowStatus', PreviousShowStatus) or
       not RegWriteDWordValue(HKCU64, 'Software\Suborno',
         'PreviousLegacyLanguageBarEnabled', LegacyEnabled) or
       not RegWriteDWordValue(HKCU64, 'Software\Suborno',
         'PreviousLangBarShowStatusExisted', PreviousShowStatusExisted) then
    begin
      Log('WARNING: Could not save the previous Windows language bar ' +
          'state; the language indicator was left unchanged.');
      Exit;
    end;
  end;

  { ShowStatus first, then the legacy bar off, so the desktop language
    bar never flashes visible while it is being removed. Failures are
    logged, not fatal: the application re-applies the same state on its
    first settings save. }
  if not RegWriteDWordValue(HKCU64, 'Software\Microsoft\CTF\LangBar',
       'ShowStatus', LANGBAR_SHOWSTATUS_HIDDEN) then
    Log('WARNING: Could not set the Windows language bar to Hidden.')
  else
  begin
    { While hiding is active the legacy bar is unconditionally OFF.
      Restoring the saved previous value here re-enabled the desktop
      bar on a real PC (PreviousLegacyLanguageBarEnabled=1); it is
      restored only on uninstall or Settings hide-off. }
    LegacyEnabled := 0;
    if SystemParametersInfoSetW(SPI_SETSYSTEMLANGUAGEBAR, 0, LegacyEnabled,
         SPIF_UPDATEINIFILE or SPIF_SENDCHANGE) then
      Log('Desktop language bar forced off while the indicator is ' +
          'hidden; previous state saved for restore.')
    else
      Log('WARNING: Could not turn the desktop language bar off.');
  end;
  RegWriteDWordValue(HKCU64, 'Software\Suborno', 'HideLanguageIndicator', 1);
end;

procedure RestoreLanguageIndicator();
var
  PreviousShowStatus: Cardinal;
  PreviousShowStatusExisted: Cardinal;
  PreviousLegacyEnabled: Cardinal;
  Success: Boolean;
begin
  if not RegQueryDWordValue(HKCU64, 'Software\Suborno',
       'PreviousLangBarShowStatusExisted', PreviousShowStatusExisted) then
  begin
    Log('No saved Windows language bar state; nothing to restore.');
    Exit;
  end;

  Success := True;
  if RegQueryDWordValue(HKCU64, 'Software\Suborno',
       'PreviousLegacyLanguageBarEnabled', PreviousLegacyEnabled) then
  begin
    if not SystemParametersInfoSetW(SPI_SETSYSTEMLANGUAGEBAR, 0,
         PreviousLegacyEnabled, SPIF_UPDATEINIFILE or SPIF_SENDCHANGE) then
      Success := False;
  end;
  if PreviousShowStatusExisted <> 0 then
  begin
    if RegQueryDWordValue(HKCU64, 'Software\Suborno',
         'PreviousLangBarShowStatus', PreviousShowStatus) then
    begin
      if not RegWriteDWordValue(HKCU64, 'Software\Microsoft\CTF\LangBar',
           'ShowStatus', PreviousShowStatus) then
        Success := False;
    end
    else
      Success := False;
  end
  else if RegValueExists(HKCU64, 'Software\Microsoft\CTF\LangBar',
            'ShowStatus') and
          not RegDeleteValue(HKCU64, 'Software\Microsoft\CTF\LangBar',
                'ShowStatus') then
    Success := False;

  if Success then
  begin
    RegDeleteValue(HKCU64, 'Software\Suborno', 'PreviousLangBarShowStatus');
    RegDeleteValue(HKCU64, 'Software\Suborno',
      'PreviousLegacyLanguageBarEnabled');
    RegDeleteValue(HKCU64, 'Software\Suborno',
      'PreviousLangBarShowStatusExisted');
    RegDeleteValue(HKCU64, 'Software\Suborno', 'HideLanguageIndicator');
    Log('Restored the Windows language indicator state saved before ' +
        'Suborno hid it.');
  end
  else
    { Keep the saved values: a reinstall must not overwrite the original
      pre-Suborno state with the hidden one. }
    Log('WARNING: Could not fully restore the Windows language ' +
        'indicator state; the saved previous values were kept.');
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
    Terminal, or another TSF client. }
  if not Exec(AppExecutable, '--quit', '', SW_HIDE,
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
      'Windows could not rename the Suborno TSF DLL for removal. Close text ' +
      'applications and retry uninstall. The TSF registration has already ' +
      'been removed; no program files were deleted yet.';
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
  if Exec(CleanupExecutable,
          '"' + ExpandConstant('{app}') + '" --restore-default-input',
          '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and
     (ResultCode = 0) then
  begin
    { The default was restored, so the captured pre-Suborno state and the
      configured marker must not survive: a stale DefaultTipConfigured
      made every later reinstall respect the restored US default forever
      (fresh Notepad typed Roman). User settings under Software\Suborno
      are otherwise preserved. }
    RegDeleteValue(HKCU64, 'Software\Suborno', 'DefaultTipConfigured');
    RegDeleteValue(HKCU64, 'Software\Suborno',
      'SessionActivatedGeneration');
    RegDeleteValue(HKCU64, 'Software\Suborno',
      'InstallSessionActivationPending');
    RegDeleteValue(HKCU64, 'Software\Suborno',
      'PreviousDefaultInputMethod');
    RegDeleteValue(HKCU64, 'Software\Suborno',
      'PreviousInputConfiguration');
    Log('Restored the US layout as the default input method and disabled ' +
        'the Suborno TIP for uninstall.');
  end
  else
    Log('WARNING: Could not restore the default input method before ' +
        'uninstall; exit code ' + IntToStr(ResultCode) + '.');
end;

var
  DeleteAllUserData: Boolean;

{ Owner decision 2026-12-23: uninstall keeps settings and learned words
  by default. Only an explicit opt-in (the "delete all data" prompt, or
  /DELETEALLDATA=1 for silent uninstall) removes HKCU\Software\Suborno
  and the per-user Suborno data folders. Program files, the DLL and the
  TSF profile are always removed and English is restored. }
function AskDeleteAllUserData(): Boolean;
var
  I: Integer;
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
  Result := MsgBox(
    'সব data মুছে ফেলো? (Delete all Suborno settings and learned words?)' +
    Chr(13) + Chr(10) + 'No = settings and learned words are kept for reinstall.',
    mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES;
end;

procedure DeleteAllUserDataNow();
begin
  if RegDeleteKeyIncludingSubkeys(HKCU64, 'Software\Suborno') then
    Log('Deleted HKCU\Software\Suborno (delete-all-data opt-in).')
  else
    Log('WARNING: Could not delete HKCU\Software\Suborno.');
  DelTree(ExpandConstant('{userappdata}\Suborno'), True, True, True);
  DelTree(ExpandConstant('{localappdata}\Suborno'), True, True, True);
  Log('Deleted per-user Suborno data folders (delete-all-data opt-in).');
end;

function InitializeUninstall(): Boolean;
var
  ErrorMessage: String;
begin
  Result := False;
  DeleteAllUserData := AskDeleteAllUserData();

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

function ShouldClaimSbdExtension: Boolean;
var
  ExistingProgId, UserChoiceProgId: String;
begin
  { Claim the .sbd default only when it is unclaimed or already
    ours. A per-user UserChoice (Windows 8+ default-app choice)
    owned by another program also blocks claiming: the user chose
    that program deliberately. }
  Result := False;
  if RegQueryStringValue(HKCU64,
       'Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\.sbd\UserChoice',
       'ProgId', UserChoiceProgId) and (UserChoiceProgId <> '') and
     (UserChoiceProgId <> 'Suborno.BinaryDictionary') then
  begin
    Log('.sbd UserChoice belongs to ' + UserChoiceProgId +
        '; keeping it, Suborno is only an Open-with choice.');
    Exit;
  end;
  if RegQueryStringValue(HKCR64, '.sbd', '', ExistingProgId) and
     (ExistingProgId <> '') and
     (ExistingProgId <> 'Suborno.BinaryDictionary') then
  begin
    Log('.sbd already belongs to ' + ExistingProgId +
        '; keeping it, Suborno is only an Open-with choice.');
    Exit;
  end;
  Result := True;
end;

procedure RemoveSbdAssociationIfOurs;
var
  ExistingProgId: String;
begin
  { Remove the .sbd default only while it still points at our
    ProgId. If the user or another program claimed .sbd after
    install, their association survives uninstall untouched. The ProgId key and OpenWithProgids value are removed by the
    Registry section uninsdelete flags. }
  if RegQueryStringValue(HKCR64, '.sbd', '', ExistingProgId) and
     (ExistingProgId = 'Suborno.BinaryDictionary') then
  begin
    RegDeleteValue(HKCR64, '.sbd', '');
    Log('Removed .sbd default association (it was Suborno''s).');
  end
  else
    Log('.sbd default is not Suborno''s; leaving association untouched.');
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
    Suborno installed with the indicator still hidden. }
  RestoreLanguageIndicator();
  if DeleteAllUserData then
    DeleteAllUserDataNow()
  else
    Log('Keeping Suborno settings and learned words for reinstall.');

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
        if not WizardSilent() then
          MsgBox('Suborno IME failed to verify Windows TSF registration. Partial registration has been rolled back.', mbError, MB_OK);
        Abort();
      end;
    end;
    Log('Verified COM CLSID and TSF LanguageProfile registration for {#MyTsfDllName}.');
    { Re-arm the one install-moment session activation on EVERY install,
      including a same-version reinstall. The version-generation marker
      alone proved nothing about other app threads (real PC: marker
      consumed, default verified, mode on, yet Explorer rename typed
      Roman and no later setup retried). The first user-context
      Suborno.exe startup consumes this request once; ordinary startups
      without it respect a later Win+Space choice. }
    if RegWriteDWordValue(HKCU64, 'Software\Suborno',
        'InstallSessionActivationPending', 1) then
      Log('Armed one install-moment session activation for first startup.')
    else
      Log('WARNING: Could not arm install-moment session activation.');
    ApplyHiddenLanguageIndicator();
  end;
end;

{ Uninstall removes application files and TSF registration; user data is kept unless the delete-all-data opt-in was chosen. }
