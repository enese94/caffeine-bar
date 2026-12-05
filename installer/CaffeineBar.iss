; Inno Setup script for Caffeine Bar (Native Win32).
;
; Produces a single Caffeine-Bar-Setup.exe that carries both x64 and arm64
; native Win32 binaries and installs whichever matches the machine.
;
; Build: iscc /DAppVersion=2.0.0 CaffeineBar.iss

#define AppName "Caffeine Bar"
#define AppExe "CaffeineBar.exe"
#define AppPublisher "Caffeine Bar Contributors"
#define AppUrl "https://github.com/enese94/caffeine-bar"

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif

[Setup]
AppId={{7B2A9C4E-5D31-4F8A-9E6B-3C1D8A0F42B7}
AppName={#AppName}
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppUrl}
AppSupportURL={#AppUrl}/issues
AppUpdatesURL={#AppUrl}/releases

DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

OutputDir=dist
OutputBaseFilename=Caffeine-Bar-Setup
SetupIconFile=..\resources\AppIcon.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}

Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible or arm64

CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "startup"; Description: "Start {#AppName} when I sign in"; GroupDescription: "Additional options:"

[Files]
Source: "payload\win-x64\*"; DestDir: "{app}"; \
  Flags: recursesubdirs createallsubdirs ignoreversion; Check: not IsArm64
Source: "payload\win-arm64\*"; DestDir: "{app}"; \
  Flags: recursesubdirs createallsubdirs ignoreversion; Check: IsArm64

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; \
  ValueType: string; ValueName: "CaffeineBar"; ValueData: """{app}\{#AppExe}"""; \
  Tasks: startup; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#AppExe}"; Description: "Run {#AppName} now"; \
  Flags: nowait postinstall skipifsilent

[Code]
function TasksExist(): Boolean;
var
  ResultCode: Integer;
begin
  Result := Exec(ExpandConstant('{sys}\schtasks.exe'),
    '/query /tn "Caffeine Bar\Disable Lid Sleep"', '', SW_HIDE,
    ewWaitUntilTerminated, ResultCode) and (ResultCode = 0);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if (CurUninstallStep = usPostUninstall) and TasksExist() then
    MsgBox('Caffeine Bar registered two scheduled tasks for "Prevent Sleep on '
      + 'Lid Close". Removing them needs administrator rights, so run this in an '
      + 'admin terminal if you want them gone:'#13#10#13#10
      + 'schtasks /delete /tn "Caffeine Bar\Disable Lid Sleep" /f'#13#10
      + 'schtasks /delete /tn "Caffeine Bar\Restore Lid Sleep" /f',
      mbInformation, MB_OK);
end;
