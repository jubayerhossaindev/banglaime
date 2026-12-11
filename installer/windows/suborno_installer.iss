; SPDX-License-Identifier: GPL-3.0-or-later
; Suborno IME — Official 64-bit Windows Inno Setup Installer Script
; Canonical path: installer/windows/suborno_installer.iss

#ifndef StagingDir
  #define StagingDir "..\..\dist\staging-x64"
#endif

#ifndef OutputDir
  #define OutputDir "..\..\dist\installer"
#endif

#define MyAppName "Suborno"
#define MyAppVersion "1.0.0"
#define MyAppVersionFull "1.0.0.0"
#define MyAppPublisher "Suborno IME Contributors"
#define MyAppExeName "Suborno.exe"
#define MyTsfDllName "SubornoTSF.dll"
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
VersionInfoCopyright=GNU GPL v3.0 or later (Derived from BornoTSF)
DefaultDirName={autopf64}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
LicenseFile=..\..\LICENSE.md
OutputDir={#OutputDir}
OutputBaseFilename=Suborno-Setup-x64
SetupIconFile=..\..\assets\icons\BornoTSF.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName=Suborno IME
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=admin
CloseApplications=yes
RestartApplications=yes
ChangesEnvironment=no
SetupLogging=yes
AllowNoIcons=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Staged x64 Release binaries only (no PDBs, no source files, no System32 copies)
Source: "{#StagingDir}\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\{#MyTsfDllName}"; DestDir: "{app}"; Flags: ignoreversion regserver 64bit uninsrestartdelete
Source: "{#StagingDir}\LICENSE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\docs\KEYBOARD_LAYOUTS.md"; DestDir: "{app}\docs"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StagingDir}\docs\LICENSE_COMPLIANCE.md"; DestDir: "{app}\docs"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StagingDir}\assets\dictionaries\ac.json"; DestDir: "{app}\assets\dictionaries"; Flags: ignoreversion
Source: "{#StagingDir}\assets\layouts\bn-khipro.mim"; DestDir: "{app}\assets\layouts"; Flags: ignoreversion
Source: "{#StagingDir}\assets\icons\*"; DestDir: "{app}\assets\icons"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\Suborno IME"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Suborno Settings"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--settings"
Name: "{group}\Suborno On-Screen Keyboard"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--osk"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Suborno IME"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--register-install-owner"; Flags: runhidden waituntilterminated runasoriginaluser
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Suborno"; Flags: nowait postinstall skipifsilent runasoriginaluser
Filename: "{app}\docs\KEYBOARD_LAYOUTS.md"; Description: "Visit Documentation"; Flags: nowait postinstall shellexec skipifsilent unchecked

[UninstallDelete]
; Remove only known product-created empty directories, deepest paths first.
; dirifempty deliberately preserves any user-created files or unknown directories.
Type: dirifempty; Name: "{app}\assets\icons"
Type: dirifempty; Name: "{app}\assets\dictionaries"
Type: dirifempty; Name: "{app}\assets\layouts"
Type: dirifempty; Name: "{app}\assets"
Type: dirifempty; Name: "{app}\docs"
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
  ErrorCode: Integer;
  AppExe: String;
begin
  Result := True;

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

  { Gracefully ask any running Suborno.exe instance to exit before replacing files }
  AppExe := ExpandConstant('{autopf64}\{#MyAppName}\{#MyAppExeName}');
  if FileExists(AppExe) then
  begin
    if not Exec(AppExe, '--quit', ExpandConstant('{sys}'), SW_HIDE, ewWaitUntilTerminated, ErrorCode) or
       (ErrorCode <> 0) then
    begin
      Log('ERROR: Suborno.exe could not shut down cleanly before file replacement.');
      if not WizardSilent() then
        MsgBox('Close Suborno and applications using its keyboard service, then run Setup again.', mbError, MB_OK);
      Result := False;
      Exit;
    end;
    Sleep(300);
  end;
end;

function InitializeUninstall(): Boolean;
var
  AppExe: String;
  Parameters: String;
  ErrorCode: Integer;
begin
  Result := True;
  AppExe := ExpandConstant('{app}\{#MyAppExeName}');
  if not FileExists(AppExe) then
  begin
    Log('Suborno.exe is missing; continuing with the remaining registered uninstall operations.');
    Exit;
  end;

  Parameters := '--uninstall-prepare';
  if UninstallSilent() then
    Parameters := Parameters + ' --silent';

  if not Exec(AppExe, Parameters, ExpandConstant('{sys}'), SW_HIDE,
              ewWaitUntilTerminated, ErrorCode) then
  begin
    Log('ERROR: Could not start Suborno uninstall preparation. Win32 error=' + IntToStr(ErrorCode));
    if not UninstallSilent() then
      MsgBox('Suborno could not prepare a safe uninstall. Close applications using the Suborno keyboard service and retry.', mbError, MB_OK);
    Result := False;
    Exit;
  end;

  if ErrorCode <> 0 then
  begin
    Log('ERROR: Suborno uninstall preparation failed with exit code ' + IntToStr(ErrorCode));
    if not UninstallSilent() then
      MsgBox('Some applications are still using Suborno. Save your work, close those applications, and run Uninstall Suborno again.', mbError, MB_OK);
    Result := False;
    Exit;
  end;

  Log('Restart Manager released SubornoTSF.dll clients, TSF registration was removed, and per-user data cleanup completed.');
end;

function IsTsfProfileRegistered(const ProfileGuid: String): Boolean;
var
  ProfileKey: String;
begin
  ProfileKey := 'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile\0x00000409\' + ProfileGuid;
  Result := RegKeyExists(HKLM64, ProfileKey);
  if not Result then
  begin
    Log('ERROR: TSF LanguageProfile registry key missing: ' + ProfileKey);
  end;
end;

function IsLegacyTsfProfileAbsent(const ProfileGuid: String): Boolean;
var
  ProfileKey: String;
begin
  ProfileKey := 'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile\0x00000409\' + ProfileGuid;
  Result := not RegKeyExists(HKLM64, ProfileKey);
  if not Result then
  begin
    Log('ERROR: Legacy Suborno TSF profile must not be visible in Windows input switcher: ' + ProfileKey);
  end;
end;

function VerifyTsfRegistration(): Boolean;
var
  InprocVal: String;
begin
  Result := False;
  if not RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32', '', InprocVal) then
  begin
    Log('ERROR: COM CLSID {#MyTsfClsid} InProcServer32 missing after registration.');
    Exit;
  end;
  if CompareText(InprocVal, ExpandConstant('{app}\{#MyTsfDllName}')) <> 0 then
  begin
    Log('ERROR: COM InProcServer32 points to an unexpected DLL path: ' + InprocVal);
    Exit;
  end;
  { One Suborno TSF profile only; all five typing layouts live inside the app. }
  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}') then Exit;
  if not IsLegacyTsfProfileAbsent('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}') then Exit;
  if not IsLegacyTsfProfileAbsent('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}') then Exit;
  if not IsLegacyTsfProfileAbsent('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}') then Exit;
  if not IsLegacyTsfProfileAbsent('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}') then Exit;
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

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
  DllPath: String;
begin
  if CurStep = ssPostInstall then
  begin
    if not VerifyTsfRegistration() then
    begin
      Log('Retrying explicit 64-bit regsvr32 registration for SubornoTSF.dll...');
      DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
      Exec(ExpandConstant('{sys}\regsvr32.exe'), '/s "' + DllPath + '"', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
      if (ResultCode <> 0) or (not VerifyTsfRegistration()) then
      begin
        RollbackRegistration();
        if not WizardSilent() then
        begin
          MsgBox('Suborno IME failed to verify Windows TSF registration. Partial registration has been rolled back.', mbError, MB_OK);
        end;
        Abort();
      end;
    end;
    Log('Verified COM CLSID and TSF LanguageProfile registration for SubornoTSF.dll.');
  end;
end;

{ The install-owner marker is recorded under the original interactive user.
  Uninstall cleanup verifies this marker before deleting the matching user profile data. }
