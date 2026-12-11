; ---------------------------------------------------------------------------
; LotusHat installer (Inno Setup 6).
;
; Bundles the published C# shell, the native engine DLL, and the demo payload
; into a single LotusHat-Setup.exe. Compile with:
;
;   ISCC.exe /DSourceDir=C:\path\to\staged\bin installer\lotushat.iss
;
; where SourceDir contains LotusHat.exe, LotusHatCore.dll and lotus_demo.dll.
; CI (release.yml) stages those three files and invokes this automatically.
; ---------------------------------------------------------------------------

#ifndef SourceDir
  #define SourceDir "..\build\stage"
#endif
#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif

[Setup]
AppId={{A6E6B6F2-0C2B-4F1E-9E8E-10D5E7C1A2B0}
AppName=LotusHat
AppVersion={#AppVersion}
AppPublisher=june-s13
AppPublisherURL=https://github.com/june-s13/Lotus-Injector
DefaultDirName={autopf}\LotusHat
DefaultGroupName=LotusHat
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\LotusHat.exe
OutputDir=dist
OutputBaseFilename=LotusHat-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64
ArchitecturesAllowed=x64
LicenseFile=..\LICENSE

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#SourceDir}\LotusHat.exe";      DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\LotusHatCore.dll";  DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\lotus_demo.dll";    DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\README.md";                   DestDir: "{app}"; Flags: ignoreversion isreadme
Source: "..\LICENSE";                     DestDir: "{app}"; Flags: ignoreversion
Source: "..\SECURITY.md";                 DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\LotusHat";           Filename: "{app}\LotusHat.exe"
Name: "{group}\Uninstall LotusHat"; Filename: "{uninstallexe}"
Name: "{autodesktop}\LotusHat";     Filename: "{app}\LotusHat.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\LotusHat.exe"; Description: "Launch LotusHat"; Flags: nowait postinstall skipifsilent

[Messages]
; A short acceptable-use reminder shown on the welcome page.
WelcomeLabel2=LotusHat is a security-research toolkit for authorized testing only.%n%nUse it solely on systems you own or have explicit written permission to test. By installing you acknowledge you are responsible for how you use it.
