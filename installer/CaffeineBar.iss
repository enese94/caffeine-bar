; Inno Setup script for Caffeine Bar (Native Win32).
;
; Produces independent interactive installers for x64 and arm64:
;   iscc /DAppVersion=2.0.0 /DTargetArch=x64 CaffeineBar.iss
;   iscc /DAppVersion=2.0.0 /DTargetArch=arm64 CaffeineBar.iss

#define AppName "Caffeine Bar"
#define AppExe "CaffeineBar.exe"
#define AppPublisher "Caffeine Bar Contributors"
#define AppUrl "https://github.com/enese94/caffeine-bar"

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif

#ifndef TargetArch
  #define TargetArch "x64"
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

; Interactive wizard pages: Welcome, Terms/License, Install Mode (Me vs All Users),
; Destination Folder, Start Menu Folder, and Tasks.
DisableWelcomePage=no
LicenseFile=..\LICENSE
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DisableDirPage=no
DisableProgramGroupPage=no

DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}

OutputDir=dist
OutputBaseFilename=Caffeine-Bar-Setup-{#TargetArch}
SetupIconFile=..\resources\AppIcon.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}

Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

#if TargetArch == "arm64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif

CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "startup"; Description: "Start {#AppName} when I sign in"; GroupDescription: "Additional options:"
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Additional options:"; Flags: unchecked

[Files]
Source: "payload\win-{#TargetArch}\*"; DestDir: "{app}"; \
  Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; \
  ValueType: string; ValueName: "CaffeineBar"; ValueData: """{app}\{#AppExe}"""; \
  Tasks: startup; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#AppExe}"; Description: "Launch {#AppName}"; \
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
