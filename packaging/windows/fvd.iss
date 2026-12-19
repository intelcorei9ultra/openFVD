; FVD++ setup wizard for Windows (Inno Setup 6).
; Built by packaging\windows\build-installer.ps1, which passes:
;   /DAppVersion=x.y   /DStageDir=<folder with FVD.exe and its DLLs>   /DOutputDir=<folder>

#ifndef AppVersion
  #define AppVersion "0.79"
#endif
#ifndef StageDir
  #error StageDir must point at the deployed FVD.exe folder
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

#define AppName "FVD++"
#define AppExe "FVD.exe"
#define ProgId "FVDPP.Project"

[Setup]
AppId={{7C1B7E52-2F4C-4B8E-9E1D-3F6A2B8D4C11}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=FVD++ contributors
AppPublisherURL=https://github.com/intelcorei9ultra/openFVD
AppSupportURL=https://github.com/intelcorei9ultra/openFVD/issues
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
; Lets the user choose "only for me" (no admin) or "all users".
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=..\..\LICENSE
SetupIconFile=..\..\resources\icons\fvd.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir={#OutputDir}
OutputBaseFilename=FVD-Setup-{#AppVersion}
ChangesAssociations=yes
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "associate"; Description: "Open .fvd project files with {#AppName}"; GroupDescription: "File types:"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\..\resources\track_styles\README.md"; DestDir: "{app}\track_styles"; DestName: "README.md"; Flags: ignoreversion

[Dirs]
; Extra .fvdtrack styles can be dropped here.
Name: "{app}\track_styles"

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
; HKA = HKLM for an all-users install, HKCU for a per-user one.
Root: HKA; Subkey: "Software\Classes\.fvd\OpenWithProgids"; ValueType: string; ValueName: "{#ProgId}"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\{#ProgId}"; ValueType: string; ValueName: ""; ValueData: "{#AppName} project"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\{#ProgId}\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\{#ProgId}\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".fvd"; ValueData: ""; Flags: uninsdeletekey

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

[Code]
// The 3D view renders with Vulkan; without a Vulkan driver FVD++ still runs
// but shows no 3D view, so warn before installing.
function InitializeSetup(): Boolean;
begin
  Result := True;
  if not FileExists(ExpandConstant('{sys}\vulkan-1.dll')) then
  begin
    Result := MsgBox('No Vulkan driver was found on this computer.' + #13#10 + #13#10 +
      'FVD++ draws its 3D view with Vulkan. Update your graphics driver ' +
      '(NVIDIA, AMD or Intel) to get it.' + #13#10 + #13#10 +
      'Install FVD++ anyway?', mbConfirmation, MB_YESNO) = IDYES;
  end;
end;
