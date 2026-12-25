; Windows installer (Inno Setup 6): dist\Luftlinie-Windows\ -> dist\Luftlinie-Windows.exe
; iscc /DVersion=1.5.0 ci\windows\luftlinie.iss
#define Src "..\..\dist\Luftlinie-Windows"
[Setup]
AppId=com.luftlinie.installer
AppName=Luftlinie + Lotse
AppVersion={#Version}
AppPublisher=Luftlinie
AppPublisherURL=https://github.com/femifleming/luftlinie
DefaultDirName={autopf}\Luftlinie
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UsedUserAreasWarning=no
OutputDir=..\..\dist
OutputBaseFilename=Luftlinie-Windows
UninstallDisplayIcon={app}\Luftlinie.exe
WizardStyle=modern
SolidCompression=yes

[Files]
Source: "{#Src}\Luftlinie\Luftlinie.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Src}\Lotse\Lotse.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Src}\Luftlinie\Luftlinie.vst3\*"; DestDir: "{commoncf64}\VST3\Luftlinie.vst3"; Flags: ignoreversion recursesubdirs
Source: "{#Src}\Lotse\Lotse.vst3\*"; DestDir: "{commoncf64}\VST3\Lotse.vst3"; Flags: ignoreversion recursesubdirs
Source: "{#Src}\Ableton Live\*.amxd"; DestDir: "{app}\Ableton Live"; Flags: ignoreversion
; straight into Live's User Library, when there is one
Source: "{#Src}\Ableton Live\*.amxd"; DestDir: "{userdocs}\Ableton\User Library\Presets\MIDI Effects\Max MIDI Effect"; Flags: ignoreversion; Check: DirExists(ExpandConstant('{userdocs}\Ableton\User Library'))

[Icons]
Name: "{autoprograms}\Luftlinie"; Filename: "{app}\Luftlinie.exe"
Name: "{autoprograms}\Lotse"; Filename: "{app}\Lotse.exe"

[Messages]
FinishedLabel=Installed. Restart your DAW if it was open.%n%nAbleton Live with Max for Live: User Library, Presets, MIDI Effects, Max MIDI Effect. Other DAWs: the VST3 plug-ins. The apps are in the Start menu.
