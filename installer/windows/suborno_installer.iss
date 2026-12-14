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
#define MyAppVersion "1.0.9"
#define MyAppVersionFull "1.0.9.0"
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
; Use Windows Restart Manager to close apps holding the installed executable or TSF DLL.
; Do not auto-restart the tray host during an in-place upgrade.
CloseApplications=yes
CloseApplicationsFilter=Suborno.exe,SubornoTSF.dll
RestartApplications=no
AlwaysRestart=no
RestartIfNeededByRun=no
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
Source: "{#StagingDir}\{#MyTsfDllName}"; DestDir: "{app}"; Flags: ignoreversion 64bit
Source: "{#StagingDir}\LICENSE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\docs\KEYBOARD_LAYOUTS.md"; DestDir: "{app}\docs"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StagingDir}\docs\LICENSE_COMPLIANCE.md"; DestDir: "{app}\docs"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#StagingDir}\assets\dictionaries\ac.json"; DestDir: "{app}\assets\dictionaries"; Flags: ignoreversion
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
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Suborno"; Flags: nowait postinstall skipifsilent runasoriginaluser
Filename: "{app}\docs\KEYBOARD_LAYOUTS.md"; Description: "Visit Documentation"; Flags: nowait postinstall shellexec skipifsilent unchecked

[UninstallRun]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--quit"; RunOnceId: "SubornoQuitBeforeUninstall"; Flags: runhidden waituntilterminated
Filename: "{sys}\regsvr32.exe"; Parameters: "/u /s ""{app}\{#MyTsfDllName}"""; RunOnceId: "SubornoUnregisterLegacyTsf"; Flags: runhidden waituntilterminated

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

function MultiStringContains(const Values, ExpectedValue: String): Boolean;
var
  Remaining, CurrentValue: String;
  SeparatorPosition: Integer;
begin
  Result := False;
  Remaining := Values;
  while Remaining <> '' do
  begin
    SeparatorPosition := Pos(#0, Remaining);
    if SeparatorPosition > 0 then
    begin
      CurrentValue := Copy(Remaining, 1, SeparatorPosition - 1);
      Delete(Remaining, 1, SeparatorPosition);
    end
    else
    begin
      CurrentValue := Remaining;
      Remaining := '';
    end;

    if CompareText(CurrentValue, ExpectedValue) = 0 then
    begin
      Result := True;
      Exit;
    end;
  end;
end;

function HasUsEnglishInputMethod(): Boolean;
var
  UserLanguages: String;
begin
  Result := False;

  { Read the 64-bit user registry view explicitly because Setup may initially
    execute in a 32-bit bootstrap context before selecting x64 install mode. }
  if not RegQueryMultiStringValue(
    HKCU64,
    'Control Panel\International\User Profile',
    'Languages',
    UserLanguages) then
  begin
    Log('English (United States) prerequisite check failed: HKCU64 user language list is unavailable.');
    Exit;
  end;

  if not MultiStringContains(UserLanguages, 'en-US') then
  begin
    Log('English (United States) prerequisite is missing from the current user language list.');
    Exit;
  end;

  if not RegValueExists(
    HKCU64,
    'Control Panel\International\User Profile\en-US',
    '0409:00000409') then
  begin
    Log('English (United States) standard keyboard TIP 0409:00000409 is not configured for the current user.');
    Exit;
  end;

  Result := True;
end;

function InitializeSetup(): Boolean;
var
  ExistingVer: String;
begin
  Result := True;

  { English (US) provides physical-key translation; Suborno does not register a Windows input profile. }
  if not HasUsEnglishInputMethod() then
  begin
    Log('Blocked setup: configure English (United States) with the standard US keyboard before installing Suborno.');
    if WizardSilent() then
    begin
      Result := False;
      Exit;
    end;

    MsgBox(
      'Suborno 1.0.9 requires English (United States) with the standard US keyboard (0409:00000409) in the current Windows user language list.' + #13#10 + #13#10 +
      'Open Settings > Time & language > Language & region, add English (United States), and ensure the US keyboard is present. Then run this installer again.' + #13#10 + #13#10 +
      'Suborno will not add a Bengali Windows language or change your Windows display language.',
      mbError,
      MB_OK);
    Result := False;
    Exit;
  end;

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

function HasAnyTsfProfile(): Boolean;
begin
  Result := RegKeyExists(
    HKLM64,
    'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile');
end;

function RemoveLegacyTsfProfiles(): Boolean;
const
  ProfileRoot = 'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile';
begin
  Result := True;
  if HasAnyTsfProfile() then
  begin
    Result := RegDeleteKeyIncludingSubkeys(HKLM64, ProfileRoot);
    if not Result then
      Log('ERROR: Could not remove the remaining legacy TSF LanguageProfile registry tree.');
  end;
end;

function VerifyTsfProfilesRemoved(): Boolean;
var
  InprocVal: String;
begin
  Result := not HasAnyTsfProfile();
  if not Result then
  begin
    Log('ERROR: One or more legacy Suborno TSF language profiles remain registered.');
    Exit;
  end;
  if RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32', '', InprocVal) then
  begin
    Log('ERROR: The legacy Suborno TSF COM server remains registered at ' + InprocVal);
    Result := False;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
  DllPath: String;
begin
  if CurStep = ssPostInstall then
  begin
    DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
    if not FileExists(DllPath) then
    begin
      Log('ERROR: SubornoTSF.dll is missing; cannot remove legacy profile registrations.');
      Abort();
    end;
    if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
                '/u /s "' + DllPath + '"', '', SW_HIDE,
                ewWaitUntilTerminated, ResultCode) then
    begin
      Log('ERROR: Could not start regsvr32 to remove legacy Suborno TSF registration.');
      Abort();
    end;
    if (ResultCode <> 0) or (not RemoveLegacyTsfProfiles()) or
       (not VerifyTsfProfilesRemoved()) then
    begin
      Log('ERROR: Legacy Suborno TSF profiles could not be removed.');
      if not WizardSilent() then
      begin
        MsgBox('Suborno could not remove old Windows language profiles. Setup stopped to avoid leaving a taskbar language indicator.', mbError, MB_OK);
      end;
      Abort();
    end;
    Log('Verified legacy Suborno TSF COM registration and language profiles are absent.');
  end;
end;

{ Per-user settings and dictionaries are intentionally preserved on uninstall.
  User-level cleanup is handled by the application while running as that user. }
