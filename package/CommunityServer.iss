; Windows installer for the server, built by .github/workflows/build.yml
; Same name and folder as the official version, so this replaces it and existing firewall rules still apply.
#ifndef Version
  #define Version "dev"
#endif

[Setup]
AppName=AudioGridder
AppVersion={#Version}
AppVerName=AudioGridder Server {#Version} (unofficial community build)
AppPublisher=AudioGridder community build (unofficial)
DefaultDirName={commonpf64}\AudioGridderServer
DefaultGroupName=AudioGridder
OutputBaseFilename=AudioGridderServer_{#Version}_Windows
ArchitecturesAllowed=x64compatible
LicenseFile=..\LICENSES.md
OutputDir=..\dist
CloseApplications=no

[Files]
Source: "..\stage\server\AudioGridderServer.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSES.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\AudioGridderServer"; Filename: "{app}\AudioGridderServer.exe"

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  FindRec: TFindRec;
begin
  Result := '';
  if FindFirst(ExpandConstant('{userappdata}\AudioGridder\audiogridderserver*.running'), FindRec) then begin
    FindClose(FindRec);
    if MsgBox('AudioGridder Server seems to be running. Please quit it with its tray icon, then click OK.',
              mbInformation, MB_OKCANCEL) = IDCANCEL then
      Result := 'Please quit AudioGridder Server first.';
  end;
end;
