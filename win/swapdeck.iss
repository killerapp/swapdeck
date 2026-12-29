; The Windows installer, made with Inno Setup 6.3 or newer. It installs for the person running it,
; without asking for an administrator, so that swapdeck can still replace its own program when it updates.
; From the repository's folder, with the files to install in .\pack:
;   ISCC.exe /DVersion=0.15.0 win\swapdeck.iss
#ifndef Version
  #error Pass the version: /DVersion=0.15.0
#endif

[Setup]
; Never change this: it is how a newer installer knows the copy it is replacing.
AppId={{8C5A1D0E-6B7F-4C2A-9E57-3D1F0B94A6C2}
AppName=swapdeck
AppVersion={#Version}
AppVerName=swapdeck
AppPublisher=killerapp
AppSupportURL=https://github.com/killerapp/swapdeck/issues
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\swapdeck
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=swapdeck.ico
UninstallDisplayIcon={app}\swapdeck.exe
LicenseFile=..\LICENSE
OutputDir=..
OutputBaseFilename=swapdeck-{#Version}-windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "..\pack\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\swapdeck"; Filename: "{app}\swapdeck.exe"

[Run]
Filename: "{app}\swapdeck.exe"; Description: "Open swapdeck"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; What the program's own updates leave behind. Settings, in %APPDATA%\swapdeck, are kept.
Type: files; Name: "{app}\swapdeck.exe.old*"
Type: filesandordirs; Name: "{app}\swapdeck-update"

[Code]
// The window and the overlay of this copy are asked to close before its files are removed. A swapdeck
// run from elsewhere is left alone.
procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Code: Integer;
  Exe: String;
begin
  if Step <> usUninstall then
    exit;
  Exe := ExpandConstant('{app}\swapdeck.exe');
  StringChangeEx(Exe, '''', '''''', True);
  Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
    '-NoProfile -Command "Get-Process swapdeck -ErrorAction SilentlyContinue | Where-Object Path -eq ''' + Exe +
    ''' | ForEach-Object { taskkill /PID $_.Id; $_.WaitForExit(5000) | Out-Null }"',
    '', SW_HIDE, ewWaitUntilTerminated, Code);
end;
