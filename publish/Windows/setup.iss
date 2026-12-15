; Inno Setup script for ROG Monitor Tool.
;
; Build the application in Release first, then compile this:
;
;     iscc setup.iss
;
; Installer.cmd beside this file does both steps from a double-click. Any
; other tree can be packed with /DSourcesFolder=<tree>\ .
;
; The version is not written here: RogMonitorTool.exe carries a VERSIONINFO
; resource (packaging\windows\RogMonitorTool.rc.in, filled in by CMake from
; project(RogMonitorTool VERSION ...)) and GetVersionNumbersString reads it
; back off the binary, so the two cannot drift apart.
;
; What ships is what the build leaves next to the binary: beyond Windows the
; executables need only the C++ runtime they were built with, which the
; build copies next to them (CMakeLists.txt).

#ifndef SourcesFolder
  #define SourcesFolder "..\..\build-windows\"
#endif

#define AppFileName "RogMonitorTool.exe"
#define CliFileName "rog-monitor-cli.exe"
#define MyAppName   "ROG Monitor Tool"
#define MyAppVer    GetVersionNumbersString(SourcesFolder + AppFileName)
; The value the application's own switch writes to have itself started with
; the session (src\app\AutostartWin.cpp, tests\tst_autostart_win.cpp):
; change them together.
#define RunKey      "Software\Microsoft\Windows\CurrentVersion\Run"
; The architecture built for, as Installer.cmd passes it (/DArch=arm64 on a
; Windows on Arm machine): the setup installs only where it runs natively.
#ifndef Arch
  #define Arch "x64"
#endif
#if Arch == "arm64"
  #define ArchAllowed "arm64"
  #define ArchSuffix  "-arm64"
#else
  #define ArchAllowed "x64compatible"
  #define ArchSuffix  ""
#endif

[Setup]
; Its own, and never another's: what ties an update to the copy installed.
AppId={{6E2B6E0B-4C1D-4E7B-9A53-7C1F0D2A9B41}
OutputBaseFilename=RogMonitorTool-{#MyAppVer}{#ArchSuffix}
AppName={#MyAppName}
AppVerName={#MyAppName} {#MyAppVer}
AppVersion={#MyAppVer}
; For this account alone, with no administrator asked for: a tray tool, and
; its switch writes this account's own Run key.
PrivilegesRequired=lowest
Uninstallable=yes
DirExistsWarning=no
Compression=bzip
SolidCompression=no
DisableDirPage=yes
DisableFinishedPage=yes
DisableProgramGroupPage=yes
DisableReadyMemo=yes
DisableReadyPage=yes
DisableStartupPrompt=yes
DisableWelcomePage=yes
UninstallDisplayIcon={app}\{#AppFileName}
; The application's own icon on the setup program too.
SetupIconFile=..\..\packaging\windows\RogMonitorTool.ico
LanguageDetectionMethod=locale
ShowLanguageDialog=no
DefaultGroupName={#MyAppName}
; {autopf} with PrivilegesRequired=lowest is this account's own programs
; folder (%LOCALAPPDATA%\Programs).
DefaultDirName={autopf}\{#MyAppName}
ArchitecturesAllowed={#ArchAllowed}
ArchitecturesInstallIn64BitMode={#ArchAllowed}
; Windows 10 1607 and later: GetDpiForWindow, for the DPI of each monitor, came
; with 1607, and the Universal CRT beneath the runtime shipped below is part
; of Windows from 10 on.
MinVersion=10.0.14393
; The copy that is running lives in the tray and has no window to close: it
; is stopped before its files are replaced ([Code]) or removed.
CloseApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[Files]
Source: "{#SourcesFolder}{#AppFileName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourcesFolder}{#CliFileName}"; DestDir: "{app}"; Flags: ignoreversion
; The C++ runtime they were built with, which the build puts next to them:
; the toolset's MSVCP140, VCRUNTIME140 and the rest of their set. In {app}
; the loader takes them before System32's, and nothing else on the machine
; sees them.
Source: "{#SourcesFolder}msvcp140*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourcesFolder}vcruntime140*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourcesFolder}concrt140.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[Tasks]
Name: StartAfterInstall; Description: Start {#MyAppName} after install

[Registry]
; Nothing is written at install -- starting with the session is the
; application's own switch -- but what the switch wrote goes with the
; application.
Root: HKCU; Subkey: "{#RunKey}"; ValueType: none; ValueName: "{#MyAppName}"; \
    Flags: dontcreatekey uninsdeletevalue

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#AppFileName}"; WorkingDir: "{app}"

[Run]
Filename: "{app}\{#AppFileName}"; WorkingDir: "{app}"; Description: "Launch {#MyAppName}"; \
    Flags: postinstall skipifsilent nowait; Tasks: StartAfterInstall

[UninstallRun]
Filename: "{sys}\taskkill.exe"; Parameters: "/im {#AppFileName} /f"; Flags: runhidden; \
    RunOnceId: "StopRogMonitorTool"

[Code]
// The copy in the tray, stopped before its files are written over. It keeps
// nothing open that stopping it could harm: each DDC/CI message is whole in
// itself.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/im {#AppFileName} /f', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Result := '';
end;
