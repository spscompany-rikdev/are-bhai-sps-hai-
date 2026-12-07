; Per-user install (no administrator prompt), so automatic updates never need UAC.
#ifndef APP_VERSION
#define APP_VERSION "0.1.0"
#endif
#ifndef DIST_DIR
#define DIST_DIR "..\dist\SPS Browser"
#endif
#ifndef ARCH
#define ARCH "windows-x64"
#endif
#if ARCH == "windows-x86"
#define SUFFIX "_x86"
#elif ARCH == "windows-arm64"
#define SUFFIX "_arm64"
#else
#define SUFFIX ""
#endif
[Setup]
AppId={{6B0E2F5C-3C7A-4D0B-9A55-5B2E1D7C8F41}
AppName=SPS Browser
AppVersion={#APP_VERSION}
AppPublisher=SPS Company
DefaultDirName={localappdata}\Programs\SPS Browser
DefaultGroupName=SPS Browser
PrivilegesRequired=lowest
; A running browser is closed first (Restart Manager) and started again afterwards, so no file is half-replaced: this is what a silent update needs.
CloseApplications=yes
RestartApplications=yes
CloseApplicationsFilter=*.exe,*.dll
UsePreviousAppDir=yes
UsePreviousGroup=yes
UsePreviousTasks=yes
DisableDirPage=auto
DisableProgramGroupPage=auto
DisableWelcomePage=yes
; /REPAIR (set by the browser's repair button) is the same silent run: every file is put back, user data in %LocalAppData%\SPS Browser is never touched.
OutputDir=..\out
OutputBaseFilename=SPS_Browser_Setup_{#APP_VERSION}{#SUFFIX}
Compression=lzma2
SolidCompression=yes
SetupIconFile=..\assets\sps.ico
LicenseFile=license_installer.txt
UninstallDisplayIcon={app}\SPS Browser.exe
#if ARCH == "windows-x86"
ArchitecturesAllowed=x86compatible
#elif ARCH == "windows-arm64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif
WizardStyle=modern
[Files]
Source: "{#DIST_DIR}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion restartreplace uninsrestartdelete
; Licence texts (always installed, also readable inside the browser: More Features > License & Legal)
Source: "..\LICENSE"; DestName: "LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\extras\SPS_BROWSER_NOTICE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\extras\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\extras\TERMS_AND_CONDITIONS.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\extras\PRIVACY_POLICY.md"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{group}\SPS Browser"; Filename: "{app}\SPS Browser.exe"
Name: "{group}\License"; Filename: "{app}\LICENSE.txt"
Name: "{autodesktop}\SPS Browser"; Filename: "{app}\SPS Browser.exe"; Tasks: desktopicon
[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked
[InstallDelete]
; files of an older version that no longer exist in the new one must not stay and mix with new ones (a common cause of a damaged install)
Type: filesandordirs; Name: "{app}\ui"
Type: filesandordirs; Name: "{app}\locales"
Type: filesandordirs; Name: "{app}\assets"
Type: files; Name: "{app}\files.manifest"

[Registry]
; Browser registration for the current user (same keys the browser writes itself in cpp/platform_win.cc). Removed again on uninstall.
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.HTML"; ValueType: string; ValueData: "SPS Browser HTML Document"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.HTML\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.HTML\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.PDF"; ValueType: string; ValueData: "SPS Browser PDF Document"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.PDF\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.PDF\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.SVG"; ValueType: string; ValueData: "SPS Browser SVG Image"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.SVG\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.SVG\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.WEBP"; ValueType: string; ValueData: "SPS Browser WebP Image"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.WEBP\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.WEBP\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.MHTML"; ValueType: string; ValueData: "SPS Browser Web Archive"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.MHTML\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.MHTML\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.URL"; ValueType: string; ValueData: "SPS Browser URL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.URL"; ValueType: string; ValueName: "URL Protocol"; ValueData: "";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.URL\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SPSBrowser.URL\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Fast, private, secure web browser";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "SPSBrowser.URL";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "SPSBrowser.URL";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "ftp"; ValueData: "SPSBrowser.URL";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".html"; ValueData: "SPSBrowser.HTML";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".htm"; ValueData: "SPSBrowser.HTML";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".xhtml"; ValueData: "SPSBrowser.HTML";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "SPSBrowser.PDF";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".svg"; ValueData: "SPSBrowser.SVG";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".webp"; ValueData: "SPSBrowser.WEBP";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mhtml"; ValueData: "SPSBrowser.MHTML";
Root: HKCU; Subkey: "Software\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mht"; ValueData: "SPSBrowser.MHTML";
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "SPS Browser"; ValueData: "Software\SPS Browser\Capabilities"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser"; ValueType: string; ValueData: "SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "SPS Browser";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Fast, private, secure web browser";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "SPSBrowser.URL";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "SPSBrowser.URL";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\URLAssociations"; ValueType: string; ValueName: "ftp"; ValueData: "SPSBrowser.URL";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".html"; ValueData: "SPSBrowser.HTML";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".htm"; ValueData: "SPSBrowser.HTML";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".xhtml"; ValueData: "SPSBrowser.HTML";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "SPSBrowser.PDF";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".svg"; ValueData: "SPSBrowser.SVG";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".webp"; ValueData: "SPSBrowser.WEBP";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mhtml"; ValueData: "SPSBrowser.MHTML";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mht"; ValueData: "SPSBrowser.MHTML";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\DefaultIcon"; ValueType: string; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\SPS Browser\shell\open\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe""";
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\SPS Browser.exe"; ValueType: string; ValueData: "{app}\SPS Browser.exe"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\.html\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.HTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.htm\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.HTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.xhtml\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.HTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.pdf\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.PDF"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.svg\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.SVG"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.webp\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.WEBP"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.mhtml\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.MHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.mht\OpenWithProgids"; ValueType: string; ValueName: "SPSBrowser.MHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.html\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.html\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.html\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.htm\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.htm\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.htm\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.xhtml\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.xhtml\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.xhtml\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.pdf\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.pdf\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.pdf\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.svg\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.svg\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.svg\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.webp\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.webp\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.webp\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mhtml\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mhtml\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mhtml\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mht\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mht\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mht\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.png\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.png\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.png\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.jpg\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.jpg\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.jpg\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.jpeg\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.jpeg\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.jpeg\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.gif\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.gif\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.gif\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.avif\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.avif\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.avif\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.txt\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.txt\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.txt\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.json\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.json\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.json\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.xml\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.xml\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.xml\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mp3\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mp3\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mp3\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mp4\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mp4\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.mp4\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.webm\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.webm\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.webm\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.ogg\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.ogg\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.ogg\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.wav\shell\SPSBrowser"; ValueType: string; ValueData: "Open with SPS Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.wav\shell\SPSBrowser"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\SPS Browser.exe"",0";
Root: HKCU; Subkey: "Software\Classes\SystemFileAssociations\.wav\shell\SPSBrowser\command"; ValueType: string; ValueData: """{app}\SPS Browser.exe"" ""%1""";
[Run]
Filename: "{app}\SPS Browser.exe"; Description: "Start SPS Browser"; Flags: nowait postinstall skipifsilent
[UninstallDelete]
Type: filesandordirs; Name: "{app}\ui"

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  { the keys above are removed by Inno itself; a default-browser choice the user made in Windows Settings is theirs to change }
  if CurUninstallStep = usPostUninstall then
    RegDeleteKeyIncludingSubkeys(HKCU, 'Software\SPS Browser');
end;
