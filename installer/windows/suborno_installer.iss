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
#define MyAppVersion "1.0.8"
#define MyAppVersionFull "1.0.8.0"
#define MyAppPublisher "Suborno IME Contributors"
#define MyAppExeName "Suborno.exe"
#define MyTsfDllSourceName "SubornoTSF.dll"
Source: "{#StagingDir}\SubornoTsfCleanup.exe"; Flags: dontcopy
#define MyTsfDllName "SubornoTSF-1.0.8.dll"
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
; Restart Manager handles the host and current versioned DLL, never old TSF DLLs held by text apps.
; Do not auto-restart the tray host during an in-place upgrade.
CloseApplications=yes
CloseApplicationsFilter=Suborno.exe,{#MyTsfDllName}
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
; Full uninstall removes the current user's startup registration and preferences.
Filename: "{sys}\reg.exe"; Parameters: "delete ""HKCU\Software\Microsoft\Windows\CurrentVersion\Run"" /v ""SubornoIME"" /f"; RunOnceId: "SubornoRemoveStartup"; Flags: runhidden waituntilterminated
Filename: "{sys}\reg.exe"; Parameters: "delete ""HKCU\Software\Suborno"" /f"; RunOnceId: "SubornoRemovePreferences"; Flags: runhidden waituntilterminated

[UninstallDelete]
; InitializeUninstall closes TSF DLL users and unregisters COM before these are removed.
Type: filesandordirs; Name: "{app}"
Type: filesandordirs; Name: "{userappdata}\Suborno"

[Code]
const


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

  { TSF profiles are intentionally registered under the existing English (US) language only. }
  if not HasUsEnglishInputMethod() then
  begin
    Log('Blocked setup: configure English (United States) with the standard US keyboard before installing Suborno.');
    if WizardSilent() then
    begin
      Result := False;
      Exit;
    end;

    MsgBox(
      'Suborno 1.0.7 requires English (United States) with the standard US keyboard (0409:00000409) in the current Windows user language list.' + #13#10 + #13#10 +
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

function IsTsfProfileRegistered(const ProfileGuid: String): Boolean;
var
  ProfileKey: String;
begin
  ProfileKey := 'SOFTWARE\Microsoft\CTF\TIP\{#MyTsfClsid}\LanguageProfile\0x00000409\' + ProfileGuid;
  Result := RegKeyExists(HKLM64, ProfileKey);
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

  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E501}') then
  begin
    Log('ERROR: Borno Phonetic profile is missing under English (United States).');
    Exit;
  end;
  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E502}') then
  begin
    Log('ERROR: Avro Phonetic profile is missing under English (United States).');
    Exit;
  end;
  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E503}') then
  begin
    Log('ERROR: Khipro profile is missing under English (United States).');
    Exit;
  end;
  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E504}') then
  begin
    Log('ERROR: National (Jatiyo) profile is missing under English (United States).');
    Exit;
  end;
  if not IsTsfProfileRegistered('{8C1F4A20-6D4E-4B12-8F21-A1B2C3D4E505}') then
  begin
    Log('ERROR: Probhat profile is missing under English (United States).');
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

var
  PreviousDllPath, CurrentDllPath: String;
  FindRec: TFindRec;
  CleanupFailed: Boolean;
begin
  { Every release has a distinct TSF DLL destination name. Existing Notepad,
    browser, or editor processes may keep older DLL images mapped, but that
    must never block registering the current version. Remove every stale DLL
    now, or queue its deletion for restart if Windows still has it loaded. }
  CleanupFailed := False;
  CurrentDllPath := ExpandConstant('{app}\{#MyTsfDllName}');
  if not FindFirst(ExpandConstant('{app}\SubornoTSF*.dll'), FindRec) then Exit;
  try
    repeat
      PreviousDllPath := ExpandConstant('{app}\') + FindRec.Name;
      if CompareText(PreviousDllPath, CurrentDllPath) <> 0 then
      begin
        if DeleteFile(PreviousDllPath) then
        begin
          Log('Removed previous TSF DLL: ' + PreviousDllPath);
        end
        begin
          Log('Previous TSF DLL is still loaded; queued deletion for next restart: ' + PreviousDllPath);
        end
        else
        begin
          CleanupFailed := True;
          Log('ERROR: Previous TSF DLL could not be deleted or queued for deletion: ' + PreviousDllPath);
        end;
      end;
    until not FindNext(FindRec);
  finally
    FindClose(FindRec);
  end;
  if CleanupFailed and not WizardSilent() then
    MsgBox('Suborno installed and registered the new version, but Windows could not remove one or more previous TSF DLL files. Close all text applications and run the installer again, or restart Windows to release the old file locks.', mbError, MB_OK);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
  AppExePath: String;
  CleanupExecutable: String;
  CleanupArguments: String;
  PreviousDllPath: String;
  UnregisterSucceeded: Boolean;
begin
  Result := '';
  AppExePath := ExpandConstant('{app}\{#MyAppExeName}');
  if FileExists(AppExePath) then
  begin
    if not Exec(AppExePath, '--quit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or
       (ResultCode <> 0) then
    begin
      Result := 'Suborno could not close its tray application. Close Suborno manually and retry setup.';
      Exit;
    end;
  end;

  ExtractTemporaryFile('SubornoTsfCleanup.exe');
  CleanupExecutable := ExpandConstant('{tmp}\SubornoTsfCleanup.exe');
  CleanupArguments := '"' + ExpandConstant('{app}') + '"';
  if WizardSilent() then
    CleanupArguments := CleanupArguments + ' --silent';

  if not Exec(CleanupExecutable, CleanupArguments, '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
  begin
    Result := 'Suborno cannot continue because one or more applications are still using its TSF DLL. Save your work, close those applications, and run setup again. No installed files have been replaced.';
    Exit;
  end;

  { Unregister the old COM/TSF server only after all processes released its DLL. }
  PreviousDllPath := '';
  if RegQueryStringValue(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32',
                         '', PreviousDllPath) then
  begin
    if FileExists(PreviousDllPath) then
    begin
      UnregisterSucceeded := Exec(
        ExpandConstant('{sys}\regsvr32.exe'),
        '/u /s "' + PreviousDllPath + '"', '', SW_HIDE,
        ewWaitUntilTerminated, ResultCode);
      if (not UnregisterSucceeded) or (ResultCode <> 0) then
      begin
        Result := 'Windows could not unregister the previous Suborno TSF version. Setup has stopped without replacing the existing files.';
        Exit;
      end;
    end
    else
    begin
      Result := 'The previous Suborno TSF registration points to a missing DLL. Repair or remove the previous registration before installing this version.';
      Exit;
    end;
  end;
end;

function InitializeUninstall(): Boolean;
var
  ResultCode: Integer;
  AppExePath: String;
  DllPath: String;
  CleanupExecutable: String;
  CleanupArguments: String;
begin
  Result := False;
  AppExePath := ExpandConstant('{app}\{#MyAppExeName}');
  if FileExists(AppExePath) then
  begin
    if not Exec(AppExePath, '--quit', '', SW_HIDE,
                ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
    begin
      Log('Could not stop Suborno.exe before uninstall. Exit code: ' + IntToStr(ResultCode));
      if not UninstallSilent then
        MsgBox('Suborno could not close its tray application. Close Suborno manually and retry uninstall.', mbError, MB_OK);
      Exit;
    end;
  end;

  ExtractTemporaryFile('SubornoTsfCleanup.exe');
  CleanupExecutable := ExpandConstant('{tmp}\SubornoTsfCleanup.exe');
  CleanupArguments := '"' + ExpandConstant('{app}') + '"';
  if UninstallSilent then
    CleanupArguments := CleanupArguments + ' --silent';

  if not Exec(CleanupExecutable, CleanupArguments, '', SW_HIDE,
              ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
  begin
    Log('TSF DLL users could not all be closed. Cleanup helper exit code: ' + IntToStr(ResultCode));
    if not UninstallSilent then
      MsgBox('Uninstall was cancelled because one or more applications still use Suborno''s TSF DLL. Save your work and close those applications, or approve force-close in the next prompt, then retry. No Suborno files have been removed.', mbError, MB_OK);
    Exit;
  end;

  { COM/TSF unregistration is checked before the uninstaller is allowed to remove files. }
  DllPath := ExpandConstant('{app}\{#MyTsfDllName}');
  if FileExists(DllPath) then
  begin
    if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
                '/u /s "' + DllPath + '"', '', SW_HIDE,
                ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
    begin
      Log('TSF COM unregistration failed with exit code: ' + IntToStr(ResultCode));
      if not UninstallSilent then
        MsgBox('Windows could not unregister Suborno''s TSF profiles. Uninstall has been cancelled; no program files were deleted.', mbError, MB_OK);
      Exit;
    end;
  end;

  if RegKeyExists(HKCR64, 'CLSID\{#MyTsfClsid}\InProcServer32') then
  begin
    Log('COM InProcServer32 key remains after TSF unregistration.');
    if not UninstallSilent then
      MsgBox('Suborno COM registration could not be removed. Uninstall has been cancelled; no program files were deleted.', mbError, MB_OK);
    Exit;
  end;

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
    if not VerifyTsfRegistration() then
    begin
      Log('Running explicit 64-bit regsvr32 registration for {#MyTsfDllName}...');
      if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
                  '/s "' + DllPath + '"', '', SW_HIDE,
                  ewWaitUntilTerminated, ResultCode) or
         (ResultCode <> 0) or (not VerifyTsfRegistration()) then
      begin
        RollbackRegistration();
        if not WizardSilent() then
          MsgBox('Suborno IME failed to verify Windows TSF registration. Partial registration has been rolled back.', mbError, MB_OK);
        Abort();
      end;
    end;
    Log('Verified COM CLSID and TSF LanguageProfile registration for {#MyTsfDllName}.');
  end;
end;

{ Per-user settings and dictionaries are intentionally preserved on uninstall.
  User-level cleanup is handled by the application while running as that user. }
