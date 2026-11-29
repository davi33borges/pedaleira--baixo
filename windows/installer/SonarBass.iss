; Instalador do SonarBass para Windows (Inno Setup 6)
; Compilado pelo GitHub Actions: iscc /DAppVersion=1.0.N /DBuildDir=... SonarBass.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build\SonarBass_artefacts\Release"
#endif

[Setup]
AppId={{6B0E5C1A-3F7D-4C2B-9A51-5B7A2E0C9D11}
AppName=SonarBass
AppVersion={#AppVersion}
AppVerName=SonarBass {#AppVersion}
AppPublisher=Davi Borges
DefaultDirName={autopf}\SonarBass
DefaultGroupName=SonarBass
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=SonarBass-Setup
SetupIconFile=..\resources\icon.ico
UninstallDisplayIcon={app}\SonarBass.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na área de trabalho"; GroupDescription: "Atalhos:"
Name: "vst3"; Description: "Instalar o plugin VST3 (para usar no DAW: Reaper, Cakewalk, Studio One...)"; GroupDescription: "Plugin:"

[Files]
Source: "{#BuildDir}\Standalone\SonarBass.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\VST3\SonarBass.vst3\*"; DestDir: "{commoncf64}\VST3\SonarBass.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Tasks: vst3

[Icons]
Name: "{group}\SonarBass"; Filename: "{app}\SonarBass.exe"
Name: "{group}\Desinstalar SonarBass"; Filename: "{uninstallexe}"
Name: "{autodesktop}\SonarBass"; Filename: "{app}\SonarBass.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\SonarBass.exe"; Description: "Abrir o SonarBass agora"; Flags: nowait postinstall skipifsilent
