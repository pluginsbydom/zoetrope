; Zoetrope installer. Build it with scripts\make-installer.ps1, which passes the version and build folder.
; "All users" puts the VST3 in C:\Program Files\Common Files\VST3 (needs admin).
; "Just me" puts it in %LOCALAPPDATA%\Programs\Common\VST3, the per-user VST3 folder.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef Artefacts
  #define Artefacts "..\build-ninja\Zoetrope_artefacts\Release"
#endif

[Setup]
AppId={{6C1E2A57-3F0B-4F57-9B1D-5A0E7D3C9E21}
AppName=Zoetrope
AppVersion={#AppVersion}
AppVerName=Zoetrope {#AppVersion}
AppPublisher=Plugins by Dom
AppPublisherURL=https://github.com/pluginsbydom/zoetrope
AppCopyright=Copyright (c) 2026 Plugins by Dom
InfoBeforeFile=LICENSING.txt
VersionInfoVersion={#AppVersion}
VersionInfoDescription=Zoetrope installer
DefaultDirName={autopf}\Plugins by Dom\Zoetrope
DefaultGroupName=Zoetrope
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=..\dist
OutputBaseFilename=Zoetrope-Setup
SetupIconFile=zoetrope.ico
UninstallDisplayIcon={app}\zoetrope.ico
UninstallDisplayName=Zoetrope {#AppVersion}
WizardStyle=modern dynamic
WizardImageFile=wizard-100.png,wizard-125.png,wizard-150.png,wizard-175.png,wizard-200.png
WizardSmallImageFile=badge-100.png,badge-125.png,badge-150.png,badge-175.png,badge-200.png
; In dark mode the dynamic style reads these instead. The art suits both.
WizardImageFileDynamicDark=wizard-100.png,wizard-125.png,wizard-150.png,wizard-175.png,wizard-200.png
WizardSmallImageFileDynamicDark=badge-100.png,badge-125.png,badge-150.png,badge-175.png,badge-200.png
WizardImageAlphaFormat=defined
DisableWelcomePage=no
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "plugin"; Description: "VST3 plugin only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (for FL Studio and other hosts)"; Types: full plugin custom; Flags: fixed
Name: "standalone"; Description: "Standalone app (plays your audio input through Zoetrope)"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Desktop shortcut for the standalone app"; Components: standalone; Flags: unchecked

[InstallDelete]
; An older bundle is removed first, so no stale files linger inside it.
Type: filesandordirs; Name: "{autocf}\VST3\Zoetrope.vst3"

[Dirs]
; Explorer shows the bundle's icon from desktop.ini only when the folder is marked system.
Name: "{autocf}\VST3\Zoetrope.vst3"; Attribs: system; Components: vst3

[Files]
Source: "{#Artefacts}\VST3\Zoetrope.vst3\*"; Excludes: "desktop.ini"; DestDir: "{autocf}\VST3\Zoetrope.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefacts}\VST3\Zoetrope.vst3\desktop.ini"; DestDir: "{autocf}\VST3\Zoetrope.vst3"; Components: vst3; Attribs: hidden system; Flags: ignoreversion
Source: "{#Artefacts}\Standalone\Zoetrope.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "zoetrope.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSING.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "AGPL-3.0.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\assets\fonts\OFL.txt"; DestDir: "{app}"; DestName: "Fonts licence (OFL).txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Zoetrope"; Filename: "{app}\Zoetrope.exe"; Components: standalone
Name: "{autodesktop}\Zoetrope"; Filename: "{app}\Zoetrope.exe"; Tasks: desktopicon

[UninstallDelete]
Type: filesandordirs; Name: "{autocf}\VST3\Zoetrope.vst3"

[Code]
procedure CurPageChanged(CurPageID: Integer);
var
  Folder: String;
begin
  if CurPageID <> wpFinished then
    Exit;
  Folder := ExpandConstant('{autocf}\VST3');
  if IsAdminInstallMode then
    WizardForm.FinishedLabel.Caption :=
      'Zoetrope is installed in ' + Folder + '.' + #13#10#13#10 +
      'In FL Studio, open Options > Manage plugins and click Find installed plugins. ' +
      'Zoetrope then appears under Effects.'
  else
    WizardForm.FinishedLabel.Caption :=
      'Zoetrope is installed for you only, in ' + Folder + '.' + #13#10#13#10 +
      'FL Studio does not look in this folder by default. In Options > Manage plugins, ' +
      'add it to the plugin search paths, then click Find installed plugins.';
  WizardForm.AdjustLabelHeight(WizardForm.FinishedLabel);
end;
