; NULL JSFX installer for Windows (Inno Setup 6). The user picks the formats (JSFX, JSFX GFX,
; VST3, CLAP), the plugins (by group or one by one) and the extras.
;
; tools/build_installer.py --os Windows copies this file next to components.iss, which holds the
; plugin tree and every file with the components it belongs to; then
;     iscc /DAppVersion=<version> null_jsfx.iss
; makes NULL-JSFX-Installer-Windows.exe. Unattended install (used by CI), e.g.
;     NULL-JSFX-Installer-Windows.exe /VERYSILENT /COMPONENTS="fmt\vst3,*fx\oneslider" /REAPERDIR="D:\REAPER"
;
; The sounds of Drum Kit and Sample Keys (extra\sounds) are not inside: about 300 MB, so the
; installer downloads NULL-JSFX-Sounds.zip of its own release (SoundsUrl, checked against
; SoundsSha256 when the build knows it), or takes the one next to the installer when it is there.
; They go to Data\null_jsfx_kits and Data\null_jsfx_keys in the REAPER resource folder, where the
; JSFX and the VST3/CLAP read them; the uninstaller removes those files again (Sounds-installed.txt).

#ifndef AppVersion
  #define AppVersion "dev"
#endif
; x64 or arm64: build_installer.py --arch writes the define at the top of the copy it makes
#ifndef Arch
  #define Arch "x64"
#endif
; the release's NULL-JSFX-Sounds.zip and its SHA-256: build_installer.py writes them at the top of
; the copy it makes (empty for a build that is not a release: then only a zip next to the installer)
#ifndef SoundsUrl
  #define SoundsUrl ""
#endif
#ifndef SoundsSha256
  #define SoundsSha256 ""
#endif
; the components of Drum Kit and Sample Keys ("fx\instruments\drum_kit or ..."): the sounds are an
; optional extra, fetched only when one of these plugins is installed too
#ifndef SoundPlugins
  #define SoundPlugins ""
#endif

[Setup]
AppId={{287A1049-D196-490D-AD87-B04B0757988D}
AppName=NULL JSFX
AppVersion={#AppVersion}
AppVerName=NULL JSFX {#AppVersion}
AppPublisher=NULL JSFX
AppPublisherURL=https://nulljsfx.tech
AppSupportURL=https://nulljsfx.tech
AppUpdatesURL=https://github.com/koulaxizis/null-jsfx/releases
DefaultDirName={autopf}\NULL JSFX
DisableDirPage=yes
DisableProgramGroupPage=yes
UninstallDisplayName=NULL JSFX
UninstallDisplayIcon={app}\null_jsfx.ico
SetupIconFile=null_jsfx.ico
OutputDir=.
#if Arch == "arm64"
OutputBaseFilename=NULL-JSFX-Installer-Windows-ARM64
; ARM64 plugins load only in ARM64 hosts, so this installer runs only on Windows on Arm
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
OutputBaseFilename=NULL-JSFX-Installer-Windows
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif
Compression=lzma2/max
SolidCompression=yes
; VST3 and CLAP belong in C:\Program Files\Common Files
PrivilegesRequired=admin
UsedUserAreasWarning=no
WizardStyle=modern
WizardSizePercent=120

[Types]
Name: full; Description: "Everything but the tablet remote"
Name: reaper; Description: "REAPER only (JSFX and JSFX GFX)"
Name: daw; Description: "Any DAW (VST3 and CLAP)"
Name: custom; Description: "Custom"; Flags: iscustom

[Components]
Name: fmt; Description: "Formats"; Types: full reaper daw
Name: fmt\jsfx; Description: "JSFX: REAPER, with REAPER's own sliders"; Types: full reaper
Name: fmt\gfx; Description: "JSFX GFX: REAPER, with the NULL JSFX interface"; Types: full reaper
Name: fmt\vst3; Description: "VST3: any DAW"; Types: full daw
Name: fmt\clap; Description: "CLAP: any DAW"; Types: full daw
Name: extra; Description: "Extras"; Types: full reaper daw
Name: extra\chains; Description: "FX chains and Style Kit track templates for REAPER (added when their plugins are)"; Types: full reaper
Name: extra\rack; Description: "Rack: up to 8 NULL JSFX effects in one VST3/CLAP"; Types: full daw
Name: extra\remote; Description: "Tablet remote for REAPER (its bridge starts with REAPER; a few steps in REAPER after)"
Name: extra\fonts; Description: "Noto Sans font, for the exact look of the GFX versions"; Types: full reaper
Name: extra\sounds; Description: "Sounds for Drum Kit and Sample Keys (about 300 MB, downloaded while installing, only with one of them)"; Types: full reaper daw
Name: fx; Description: "Plugins"; Types: full reaper daw

#include "components.iss"

[Files]
Source: "null_jsfx.ico"; DestDir: "{app}"; Flags: ignoreversion

[Messages]
WelcomeLabel2=This installs NULL JSFX {#AppVersion}: free audio plugins as JSFX for REAPER and as VST3 and CLAP for any DAW. On the next pages you pick the formats, the plugins (all, a group like One Slider, or single ones) and the extras.%n%nWant to try them first? The same effects run in your browser as web plugins in orOS Studio: useoros.online/studio
SelectComponentsDesc=Pick the formats, the plugins and the extras.
SelectComponentsLabel2=Tick the formats you need and the plugins you want, by group or one by one. Click Next when you are ready.
FinishedLabel=NULL JSFX is installed. REAPER: open the FX browser and press F5 (or restart REAPER). Other DAWs: rescan plugins; they are listed under NULL JSFX.

[Code]
var
  ReaperPage: TInputDirWizardPage;
  DownloadPage: TDownloadWizardPage;
  SoundsZip: String;
  StudioLink: TNewStaticText;
  SupportText: TNewStaticText;
  SupportLink: TNewStaticText;

function ReaperDir(Param: String): String;
begin
  Result := ReaperPage.Values[0];
end;

function NeedsReaper: Boolean;
begin
  Result := WizardIsComponentSelected('fmt\jsfx') or WizardIsComponentSelected('fmt\gfx') or
    WizardIsComponentSelected('extra\remote');
end;

procedure StudioClick(Sender: TObject);
var
  Code: Integer;
begin
  ShellExecAsOriginalUser('open', 'https://useoros.online/studio/', '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

procedure SupportClick(Sender: TObject);
var
  Code: Integer;
begin
  ShellExecAsOriginalUser('open', 'https://nulljsfx.tech/support/', '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

procedure InitializeWizard;
begin
  ReaperPage := CreateInputDirPage(wpSelectComponents, 'REAPER resource folder',
    'Where should the REAPER parts go?',
    'The JSFX, FX chains and remote go into the REAPER resource folder (in REAPER: Options > ' +
    'Show REAPER resource path). Change it for a portable REAPER, then click Next.',
    False, '');
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing), SetupMessage(msgPreparingDesc), nil);
  ReaperPage.Add('');
  ReaperPage.Values[0] := ExpandConstant('{param:REAPERDIR|{userappdata}\REAPER}');

  StudioLink := TNewStaticText.Create(WizardForm);
  StudioLink.Parent := WizardForm.FinishedPage;
  StudioLink.Caption := 'Try the effects in your browser too: orOS Studio web plugins';
  StudioLink.Cursor := crHand;
  StudioLink.Font.Style := [fsUnderline];
  StudioLink.Font.Color := clHotLight;
  StudioLink.OnClick := @StudioClick;

  SupportText := TNewStaticText.Create(WizardForm);
  SupportText.Parent := WizardForm.FinishedPage;
  SupportText.AutoSize := False;
  SupportText.WordWrap := True;
  SupportText.Caption := 'NULL JSFX is free and made by one person, and it stays that way. If it helps ' +
    'your music, you can support it with a t-shirt, mug or sticker, or a one-time donation:';
  SupportLink := TNewStaticText.Create(WizardForm);
  SupportLink.Parent := WizardForm.FinishedPage;
  SupportLink.Caption := 'Ways to support NULL JSFX';
  SupportLink.Cursor := crHand;
  SupportLink.Font.Style := [fsUnderline];
  SupportLink.Font.Color := clHotLight;
  SupportLink.OnClick := @SupportClick;
end;

{ Adds the factory presets in Src (a REAPER user preset file, presets\*.ini) to Dst in REAPER's
  presets folder. A missing Dst is simply copied; an existing one holds presets the user saved, so
  ours go after them, and names that are already there are left alone. }
procedure MergePresets(Src, Dst: String);
var
  N, M, I, J: Integer;
  Name, Sec: String;
  Found: Boolean;
begin
  if not FileExists(Dst) then
  begin
    ForceDirectories(ExtractFileDir(Dst));
    FileCopy(Src, Dst, False);
    exit;
  end;
  N := GetIniInt('General', 'NbPresets', 0, 0, 0, Dst);
  M := GetIniInt('General', 'NbPresets', 0, 0, 0, Src);
  for I := 0 to M - 1 do
  begin
    Sec := 'Preset' + IntToStr(I);
    Name := GetIniString(Sec, 'Name', '', Src);
    Found := False;
    for J := 0 to N - 1 do
      if GetIniString('Preset' + IntToStr(J), 'Name', '', Dst) = Name then
        Found := True;
    if not Found then
    begin
      SetIniString('Preset' + IntToStr(N), 'Data', GetIniString(Sec, 'Data', '', Src), Dst);
      SetIniString('Preset' + IntToStr(N), 'Len', GetIniString(Sec, 'Len', '', Src), Dst);
      SetIniString('Preset' + IntToStr(N), 'Name', Name, Dst);
      N := N + 1;
    end;
  end;
  SetIniInt('General', 'NbPresets', N, Dst);
end;

{ Our blocks in REAPER's Scripts\__startup.lua, each from "-- BEGIN NULL JSFX <name>" to
  "-- END NULL JSFX <name>": AddStartup puts one at the end of the file. The remote's bridge starts
  with REAPER (Remote-startup.lua, from remote/startup.lua), and the plugins' REAPER actions go in
  the action list while Scripts\null_jsfx holds one of them (Actions-startup.lua, from
  installer/actions_startup.lua, Bible B41); the uninstaller takes both out. The user's own lines
  stay byte for byte: the file is handled as raw bytes (AnsiString) and only our ASCII blocks are cut. }
const
  StartupBegin = '-- BEGIN NULL JSFX ';
  StartupEnd = '-- END NULL JSFX ';

{ The position of the ASCII text Sub in the bytes S from From on, or 0. }
function FindBytes(const S: AnsiString; const Sub: String; From: Integer): Integer;
var
  I, J: Integer;
  Same: Boolean;
begin
  Result := 0;
  for I := From to Length(S) - Length(Sub) + 1 do
  begin
    Same := True;
    for J := 1 to Length(Sub) do
      if Ord(S[I + J - 1]) <> Ord(Sub[J]) then
      begin
        Same := False;
        break;
      end;
    if Same then
    begin
      Result := I;
      exit;
    end;
  end;
end;

{ S without our block Name (Remote or Actions), each copy up to the end of its END line. }
function StripStartup(S: AnsiString; const Name: String): AnsiString;
var
  B, E: Integer;
begin
  Result := S;
  B := FindBytes(Result, StartupBegin + Name, 1);
  while B > 0 do
  begin
    E := FindBytes(Result, StartupEnd + Name, B);
    if E = 0 then
      E := Length(Result)
    else
    begin
      E := E + Length(StartupEnd + Name) - 1;
      while (E < Length(Result)) and (Ord(Result[E + 1]) <> 10) do
        E := E + 1;
      if E < Length(Result) then
        E := E + 1;
    end;
    Result := Copy(Result, 1, B - 1) + Copy(Result, E + 1, Length(Result) - E);
    B := FindBytes(Result, StartupBegin + Name, 1);
  end;
end;

{ True when S holds anything but spaces and line breaks. }
function HasText(const S: AnsiString): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to Length(S) do
    if Ord(S[I]) > 32 then
    begin
      Result := True;
      exit;
    end;
end;

function StartupNote: String;
begin
  Result := ExpandConstant('{app}\Remote-startup-path.txt');
end;

procedure AddStartup(Src, Dst, Name: String);
var
  Text, Ours: AnsiString;
  Note: TArrayOfString;
begin
  if not LoadStringFromFile(Src, Ours) then
    exit;
  if not LoadStringFromFile(Dst, Text) then
    Text := '';
  Text := StripStartup(Text, Name);
  if (Length(Text) > 0) and (Ord(Text[Length(Text)]) <> 10) then
    Text := Text + #13#10;
  ForceDirectories(ExtractFileDir(Dst));
  if SaveStringToFile(Dst, Text + Ours, False) then
  begin
    SetArrayLength(Note, 1);
    Note[0] := Dst;
    SaveStringsToUTF8File(StartupNote, Note, False);
  end;
end;

procedure RemoveStartup;
var
  Note: TArrayOfString;
  Text: AnsiString;
begin
  if not LoadStringsFromFile(StartupNote, Note) or (GetArrayLength(Note) = 0) then
    exit;
  if LoadStringFromFile(Note[0], Text) then
  begin
    Text := StripStartup(StripStartup(Text, 'Remote'), 'Actions');
    if HasText(Text) then
      SaveStringToFile(Note[0], Text, False)
    else
      DeleteFile(Note[0]);
  end;
  DeleteFile(StartupNote);
end;

{ The sounds of Drum Kit and Sample Keys. NextButtonClick (also called in a silent install, on
  the Ready page) finds the zip: next to the installer, or downloaded from the release into
  the temporary folder. A failed download leaves SoundsZip empty: the plugins are installed all the same. }
const
  SoundsName = 'NULL-JSFX-Sounds.zip';

function SoundsNote: String;
begin
  Result := ExpandConstant('{app}\Sounds-installed.txt');
end;

procedure FetchSounds;
var
  Local: String;
begin
  SoundsZip := '';
  Local := ExpandConstant('{src}\') + SoundsName;
  if FileExists(Local) then
  begin
    SoundsZip := Local;
    exit;
  end;
  if '{#SoundsUrl}' = '' then
  begin
    Log('Sounds: no ' + SoundsName + ' next to the installer and no release to download it from');
    exit;
  end;
  try
    if WizardSilent then
      DownloadTemporaryFile('{#SoundsUrl}', SoundsName, '{#SoundsSha256}', nil)
    else
    begin
      DownloadPage.Clear;
      DownloadPage.Add('{#SoundsUrl}', SoundsName, '{#SoundsSha256}');
      DownloadPage.Show;
      try
        DownloadPage.Download;
      finally
        DownloadPage.Hide;
      end;
    end;
    SoundsZip := ExpandConstant('{tmp}\') + SoundsName;
  except
    Log('Sounds: download failed: ' + GetExceptionMessage);
    SuppressibleMsgBox('The sounds of Drum Kit and Sample Keys could not be downloaded (' +
      GetExceptionMessage + '). The plugins are installed without them: download ' + SoundsName +
      ' from nulljsfx.tech later and follow its INSTALL.txt, or turn on the sounds in the NULL JSFX Hub.',
      mbError, MB_OK, IDOK);
  end;
end;

{ True when Drum Kit or Sample Keys is here already, from an earlier install or the Hub. }
function SoundPluginHere: Boolean;
var
  I: Integer;
  P: String;
begin
  Result := False;
  for I := 0 to 1 do
  begin
    if I = 0 then P := 'drum_kit' else P := 'sample_keys';
    if FileExists(ReaperDir('') + '\Effects\null_jsfx\' + P + '.jsfx') or
       DirExists(ExpandConstant('{commoncf64}\VST3\NULL JSFX\null_jsfx_') + P + '.vst3') or
       FileExists(ExpandConstant('{commoncf64}\CLAP\NULL JSFX\null_jsfx_') + P + '.clap') then
      Result := True;
  end;
end;

{ The sounds are wanted: their extra is ticked, and Drum Kit or Sample Keys (the only plugins that
  read them) is ticked too or here already, so ticking "everything" for other plugins never
  downloads 300 MB for nothing. }
function WantsSounds: Boolean;
begin
  Result := WizardIsComponentSelected('extra\sounds') and
    ((('{#SoundPlugins}' <> '') and WizardIsComponentSelected('{#SoundPlugins}')) or SoundPluginHere);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = wpReady) and WantsSounds then
    FetchSounds;
end;

{ Takes away the sound files the last install put in (Sounds-installed.txt), and their folders
  when nothing else is left in them. }
procedure RemoveSounds;
var
  Note: TArrayOfString;
  I: Integer;
begin
  if not LoadStringsFromFile(SoundsNote, Note) then
    exit;
  for I := 0 to GetArrayLength(Note) - 1 do
    if Note[I] <> '' then
      DeleteFile(Note[I]);
  for I := 0 to GetArrayLength(Note) - 1 do
    if Note[I] <> '' then
      RemoveDir(ExtractFileDir(Note[I]));
  DeleteFile(SoundsNote);
end;

{ Unpacks the zip (Windows' own tar.exe, else PowerShell) into the temporary folder and copies the files of
  Data\null_jsfx_kits and Data\null_jsfx_keys into REAPER's Data folder, noting each one for the
  uninstaller. The files of the sounds installed before go first, so none is left over. The
  user's own kits and instruments (user-01 to user-16) are never touched. }
procedure InstallSounds;
var
  Tmp, Top, Dir, Dest, Kind: String;
  Find: TFindRec;
  List: TArrayOfString;
  K, N, Code: Integer;
begin
  if SoundsZip = '' then
    exit;
  Tmp := ExpandConstant('{tmp}\sounds');
  Top := Tmp + '\NULL-JSFX-Sounds\Data\';
  ForceDirectories(Tmp);
  if not Exec(ExpandConstant('{sys}\tar.exe'), '-xf "' + SoundsZip + '" -C "' + Tmp + '"', '', SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
    Exec('powershell.exe', '-NoProfile -NonInteractive -Command "Expand-Archive -LiteralPath ' + #39 + SoundsZip + #39 +
      ' -DestinationPath ' + #39 + Tmp + #39 + ' -Force"', '', SW_HIDE, ewWaitUntilTerminated, Code);
  if not DirExists(Top + 'null_jsfx_kits') and not DirExists(Top + 'null_jsfx_keys') then
  begin
    Log('Sounds: ' + SoundsZip + ' could not be unpacked');
    SuppressibleMsgBox('The sounds of Drum Kit and Sample Keys could not be unpacked. The plugins are installed without them.', mbError, MB_OK, IDOK);
    exit;
  end;
  RemoveSounds;
  N := 0;
  for K := 0 to 1 do
  begin
    if K = 0 then Kind := 'null_jsfx_kits' else Kind := 'null_jsfx_keys';
    Dir := Top + Kind;
    if FindFirst(Dir + '\*', Find) then
    begin
      try
        repeat
          if (Find.Attributes and FILE_ATTRIBUTE_DIRECTORY = 0) and (Pos('user-', Lowercase(Find.Name)) <> 1) then
          begin
            Dest := ReaperDir('') + '\Data\' + Kind + '\' + Find.Name;
            ForceDirectories(ExtractFileDir(Dest));
            if FileCopy(Dir + '\' + Find.Name, Dest, False) then
            begin
              SetArrayLength(List, N + 1);
              List[N] := Dest;
              N := N + 1;
            end
            else
              Log('Sounds: could not copy ' + Find.Name + ' to ' + Dest);
          end;
        until not FindNext(Find);
      finally
        FindClose(Find);
      end;
    end;
  end;
  SaveStringsToUTF8File(SoundsNote, List, False);
  DelTree(Tmp, True, True, True);
  Log('Sounds: ' + IntToStr(N) + ' files in ' + ReaperDir('') + '\Data');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    RemoveStartup;
    RemoveSounds;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Find: TFindRec;
  Dir: String;
begin
  Dir := ExpandConstant('{app}\presets');
  { only the preset files of the plugins picked this time }
  if CurStep = ssInstall then
    DelTree(Dir, True, True, True);
  { the JSFX's (js-*.ini) and, since 4.7, the VST3's and CLAP's (vst3-*.ini, clap-*.ini) }
  if (CurStep = ssPostInstall) and FindFirst(Dir + '\*.ini', Find) then
  begin
    try
      repeat
        MergePresets(Dir + '\' + Find.Name, ReaperDir('') + '\presets\' + Find.Name);
      until not FindNext(Find);
    finally
      FindClose(Find);
    end;
  end;
  { the remote's bridge starts with REAPER }
  if (CurStep = ssPostInstall) and WizardIsComponentSelected('extra\remote') then
    AddStartup(ExpandConstant('{app}\Remote-startup.lua'), ReaperDir('') + '\Scripts\__startup.lua', 'Remote');
  { the plugins' REAPER actions go in REAPER's action list }
  if (CurStep = ssPostInstall) and (ReaperDir('') <> '') and FindFirst(ReaperDir('') + '\Scripts\null_jsfx\null_jsfx_*.lua', Find) then
  begin
    FindClose(Find);
    AddStartup(ExpandConstant('{app}\Actions-startup.lua'), ReaperDir('') + '\Scripts\__startup.lua', 'Actions');
  end;
  { the sounds of Drum Kit and Sample Keys, from the zip NextButtonClick found }
  if (CurStep = ssPostInstall) and WantsSounds then
    InstallSounds;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = ReaperPage.ID) and not NeedsReaper;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpFinished then
  begin
    StudioLink.Left := WizardForm.FinishedLabel.Left;
    StudioLink.Top := WizardForm.FinishedLabel.Top + WizardForm.FinishedLabel.Height + ScaleY(16);
    SupportText.Left := StudioLink.Left;
    SupportText.Width := WizardForm.FinishedLabel.Width;
    SupportText.Height := ScaleY(30);
    SupportText.Top := StudioLink.Top + StudioLink.Height + ScaleY(20);
    SupportLink.Left := StudioLink.Left;
    SupportLink.Top := SupportText.Top + SupportText.Height + ScaleY(4);
  end;
end;
