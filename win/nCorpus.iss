#define Product "nCorpus"
#define Version "1.0.0"
#define SourceBundle "..\dist\nCorpus.vst3"
#define Assets "..\build\windows-installer"

[Setup]
AppId={{84A761E4-02B2-4D11-A645-BB5FD87864F0}
AppName={#Product}
AppVersion={#Version}
AppVerName=nCorpus 1.0 (VST3 x64)
AppPublisher=ny1u
VersionInfoCompany=ny1u
VersionInfoDescription=nCorpus VST3 for Windows x64
VersionInfoVersion={#Version}.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
DefaultDirName={code:PluginDirectory}
AppendDefaultDirName=no
DirExistsWarning=no
DisableDirPage=no
DisableWelcomePage=no
DisableProgramGroupPage=yes
DisableReadyPage=yes
#ifdef PayloadTest
Uninstallable=no
CreateUninstallRegKey=no
UsePreviousAppDir=no
UsePreviousLanguage=no
#else
UninstallFilesDir={autopf}\ny1u\nCorpus
UninstallDisplayName=nCorpus (VST3 x64)
UninstallDisplayIcon={autopf}\ny1u\nCorpus\nCorpus.ico
#endif
WizardStyle=modern dark includetitlebar
WizardBackColor=#372f36
WizardImageFile={#Assets}\panel.png
WizardSmallImageFile={#Assets}\mark.png
SetupIconFile={#Assets}\nCorpus.ico
ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage
#ifndef PayloadTest
UsePreviousLanguage=yes
#endif
CloseApplications=no
RestartApplications=no
Compression=lzma2/max
SolidCompression=yes
OutputDir=..\dist
OutputBaseFilename=nCorpus-Windows-x64-Setup

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[Messages]
en.WelcomeLabel1=Install nCorpus
ru.WelcomeLabel1=Установка nCorpus
en.WelcomeLabel2=Audio effect for Windows  ·  VST3  ·  64-bit%n%nClose your DAW before continuing. On the next screen, choose the VST3 folder your DAW scans.%n%nVersion {#Version}  /  ny1u
ru.WelcomeLabel2=Аудиоэффект для Windows  ·  VST3  ·  64 бит%n%nПеред установкой закройте DAW. На следующем шаге выберите папку VST3, которую сканирует ваша DAW.%n%nВерсия {#Version}  /  ny1u
en.SelectDirLabel3=VST3 plug-in folder
ru.SelectDirLabel3=Папка для плагина VST3
en.SelectDirDesc=Where should nCorpus be installed?
ru.SelectDirDesc=Куда установить nCorpus?
en.SelectDirBrowseLabel=Keep the standard path or click Browse to select a folder. The installer will create nCorpus.vst3 inside it.
ru.SelectDirBrowseLabel=Оставьте стандартный путь или нажмите «Обзор». Установщик создаст nCorpus.vst3 внутри выбранной папки.
en.FinishedHeadingLabel=nCorpus is installed
ru.FinishedHeadingLabel=nCorpus установлен
en.FinishedLabelNoIcons=Open your DAW and find ny1u → nCorpus in the VST3 effects list.%n%nIf you chose a custom folder, add it to the plug-in scan paths and rescan.
ru.FinishedLabelNoIcons=Откройте DAW и найдите ny1u → nCorpus в списке эффектов VST3.%n%nЕсли вы выбрали другую папку, добавьте её в пути сканирования DAW и обновите список плагинов.

[CustomMessages]
en.ParentFolder=Select the folder that should contain nCorpus.vst3, not a .vst3 bundle.
ru.ParentFolder=Выберите родительскую папку для nCorpus.vst3. Путь не должен оканчиваться на .vst3.
en.Conflict=A file named nCorpus.vst3 already exists here. Back it up or choose a different folder.
ru.Conflict=Здесь уже есть файл nCorpus.vst3. Сохраните его копию и переместите файл или выберите другую папку.

[Files]
Source: "{#SourceBundle}\Contents\x86_64-win\nCorpus.vst3"; DestDir: "{app}\nCorpus.vst3\Contents\x86_64-win"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\moduleinfo.json"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\OFL.txt"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\LICENSE"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\COPYING.txt"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\THIRD_PARTY_NOTICES.md"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\JUCE-LICENSE.txt"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
Source: "{#SourceBundle}\Contents\Resources\VST3-SDK-LICENSE.txt"; DestDir: "{app}\nCorpus.vst3\Contents\Resources"; Flags: ignoreversion
#ifndef PayloadTest
Source: "{#Assets}\nCorpus.ico"; DestDir: "{autopf}\ny1u\nCorpus"; Flags: ignoreversion
Source: "..\JUCE-LICENSE.txt"; DestDir: "{autopf}\ny1u\nCorpus"; Flags: ignoreversion
Source: "..\VST3-SDK-LICENSE.txt"; DestDir: "{autopf}\ny1u\nCorpus"; Flags: ignoreversion

#endif

[Code]
function PluginDirectory(Param: String): String;
begin
  if IsAdminInstallMode then
    Result := ExpandConstant('{commoncf64}\VST3')
  else
    Result := ExpandConstant('{localappdata}\Programs\Common\VST3');
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Folder: String;
begin
  Folder := RemoveBackslashUnlessRoot(WizardDirValue);
  if CompareText(ExtractFileExt(Folder), '.vst3') = 0 then
    Result := CustomMessage('ParentFolder')
  else if FileExists(AddBackslash(Folder) + 'nCorpus.vst3') then
    Result := CustomMessage('Conflict');
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpSelectDir then
    WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall);
end;

