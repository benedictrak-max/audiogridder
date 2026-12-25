; Windows installer for the VST3 and CLAP plugins, built by .github/workflows/build.yml
#ifndef Version
  #define Version "dev"
#endif

[Setup]
AppName=AudioGridder Plugin
AppVersion={#Version}
AppVerName=AudioGridder Plugin {#Version} (unofficial community build)
AppPublisher=AudioGridder community build (unofficial)
DefaultDirName={commonpf64}\AudioGridderPluginTray
DefaultGroupName=AudioGridder
OutputBaseFilename=AudioGridderPlugin_{#Version}_Windows
ArchitecturesAllowed=x64compatible
LicenseFile=..\LICENSES.md
OutputDir=..\dist

[Files]
Source: "..\stage\vst3\*.vst3"; DestDir: "{commoncf64}\VST3"; Flags: ignoreversion
Source: "..\stage\clap\*.clap"; DestDir: "{commoncf64}\CLAP"; Flags: ignoreversion
Source: "..\stage\tray\AudioGridderPluginTray.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSES.md"; DestDir: "{app}"; Flags: ignoreversion
