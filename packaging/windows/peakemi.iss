; PeakEmi installer for Windows (Inno Setup 6).
;
; Built by the release workflow from the same staged folder as the zip:
;
;     ISCC.exe /DAppVersion=0.9.0 /DStageDir=stage\PeakEmi /DOutputDir=. ^
;              /DOutputBase=PeakEmi-0.9.0-windows-x64-setup packaging\windows\peakemi.iss
;
; It installs for the current user, under %LOCALAPPDATA%\Programs\PeakEmi, so
; neither installing nor the upgrade PeakEmi starts itself (Help > Check for
; updates) needs administrator rights. The dialog still offers an install for
; all users. A newer version installs over an older one: the AppId below never
; changes.

#ifndef AppVersion
  #error Pass /DAppVersion=<version>
#endif
#ifndef StageDir
  #error Pass /DStageDir=<folder with peakemi.exe and its Qt libraries>
#endif
; Refuse an incomplete stage, including when built outside the release workflow.
#if !FileExists(StageDir + "\scripts\compare-dut.ps1")
  #error The DUT comparison template is missing from StageDir\scripts
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif
#ifndef OutputBase
  #define OutputBase "PeakEmi-" + AppVersion + "-windows-x64-setup"
#endif

[Setup]
AppId={{D958D92D-BD31-4F73-87B0-83182B7B7903}
AppName=PeakEmi
AppVersion={#AppVersion}
AppVerName=PeakEmi {#AppVersion}
AppPublisher=PeakEmi
AppPublisherURL=https://github.com/TVAVAE/peakemi
AppSupportURL=https://github.com/TVAVAE/peakemi/issues
AppUpdatesURL=https://github.com/TVAVAE/peakemi/releases
DefaultDirName={autopf}\PeakEmi
DefaultGroupName=PeakEmi
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBase}
SetupIconFile=..\..\resources\peakemi.ico
UninstallDisplayIcon={app}\peakemi.exe
UninstallDisplayName=PeakEmi
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; PeakEmi still open is closed before its files are replaced.
CloseApplications=force
RestartApplications=no
VersionInfoVersion={#AppVersion}
VersionInfoProductName=PeakEmi
VersionInfoDescription=PeakEmi installer

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[InstallDelete]
; What an older version installed and this one no longer has is not left
; behind to be loaded: Qt plugins in particular are found by folder.
Type: filesandordirs; Name: "{app}\platforms"
Type: filesandordirs; Name: "{app}\styles"
Type: filesandordirs; Name: "{app}\imageformats"
Type: filesandordirs; Name: "{app}\iconengines"
Type: filesandordirs; Name: "{app}\tls"
Type: filesandordirs; Name: "{app}\networkinformation"
Type: filesandordirs; Name: "{app}\generic"
Type: filesandordirs; Name: "{app}\translations"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\PeakEmi"; Filename: "{app}\peakemi.exe"
Name: "{group}\Uninstall PeakEmi"; Filename: "{uninstallexe}"
Name: "{autodesktop}\PeakEmi"; Filename: "{app}\peakemi.exe"; Tasks: desktopicon

[Run]
; After an install by hand: offered on the last page.
Filename: "{app}\peakemi.exe"; Description: "{cm:LaunchProgram,PeakEmi}"; Flags: nowait postinstall skipifsilent
; After an upgrade PeakEmi started (/update=1, silent): PeakEmi again, as it was left --
; as the user who started it, not with the administrator rights an install for all
; users was given.
Filename: "{app}\peakemi.exe"; Flags: nowait runasoriginaluser; Check: IsUpdateFromPeakEmi

[Code]
function IsUpdateFromPeakEmi: Boolean;
begin
  Result := ExpandConstant('{param:update|0}') = '1';
end;
