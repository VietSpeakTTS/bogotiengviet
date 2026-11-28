; Én Key - Bộ gõ tiếng Việt — Inno Setup script (UTF-8 with BOM). Build: scripts\package.ps1
; Elevated Setup registers the product's own TIP for x64 and x86; the EXE runs asInvoker.
; Product identity is passed by package.ps1 from resources\app_info.h (/DAppName=… etc.);
; the defaults below only make a standalone ISCC run possible.
#ifndef AppName
  #define AppName "Én Key - Bộ gõ tiếng Việt"
#endif
#ifndef BrandName
  #define BrandName "Én Key"
#endif
#ifndef Publisher
  #define Publisher "ENXanh Labs"
#endif
#ifndef AppVer
  #define AppVer "1.0.0"
#endif
#ifndef Description
  #define Description "Smart Keyboard & Desktop Tools"
#endif
#ifndef Copyright
  #define Copyright "Copyright © 2026 ENXanh Labs. All rights reserved."
#endif
#ifndef ExeName
  #define ExeName "enkey.exe"
#endif
#ifndef Website
  #define Website "https://bogotiengviet.com"
#endif
#ifndef SetupBase
  #define SetupBase "EnKey-Setup"
#endif
#define Stage "..\stage\package"
#ifndef Build
  #define Build "0"
#endif
; Versioned TIP folder: a DLL still loaded by running apps never blocks an upgrade.
#define TipVer AppVer + "." + Build

[Setup]
; AppId and the install folder are technical identifiers kept unchanged so an upgrade replaces the
; earlier "Bộ gõ tiếng Việt" install in place (no second product, no second running IME).
AppId={{C30FD174-9EAF-48D0-811D-A2B0B0D3F18D}
AppName={#AppName}
AppVersion={#AppVer}
AppVerName={#AppName} {#AppVer}
AppPublisher={#Publisher}
AppCopyright={#Copyright}
; Official website (Apps & Features "URLInfoAbout" / "HelpLink"). No AppUpdatesURL: no update page has been provided.
AppPublisherURL={#Website}
AppSupportURL={#Website}
VersionInfoVersion={#AppVer}.0
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVer}
VersionInfoCompany={#Publisher}
VersionInfoDescription={#AppName} Setup
VersionInfoCopyright={#Copyright}
DefaultDirName={autopf}\BoGoTiengViet
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
PrivilegesRequired=admin
MinVersion=10.0.17763
OutputDir=..\dist
OutputBaseFilename={#SetupBase}-{#AppVer}-x64
SetupIconFile=..\resources\app.ico
UninstallDisplayIcon={app}\{#ExeName}
UninstallDisplayName={#AppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=no
RestartApplications=no
SetupLogging=yes

[Messages]
WelcomeLabel1=Cài đặt {#AppName}
WelcomeLabel2=Chương trình sẽ cài {#AppName} {#AppVer} — {#Description} (TSF x64 và x86) vào máy.%n%nNên tạm tắt bộ gõ tiếng Việt khác (UniKey, EVKey…) khi dùng thử để tránh hai bộ gõ cùng xử lý phím.
FinishedLabel=Đã cài xong. Nhấn Win+Space và chọn “{#AppName}” để bắt đầu gõ.
ClickFinish=Nhấn Finish để đóng.

[Tasks]
Name: "startup"; Description: "Chạy {#BrandName} cùng Windows (cho tài khoản đang dùng)"; Flags: unchecked
Name: "addkbd"; Description: "Thêm {#BrandName} vào danh sách bàn phím của tôi (không đặt làm mặc định)"
Name: "desktopicon"; Description: "Tạo lối tắt {#AppName} trên Desktop"; Flags: unchecked

[Files]
Source: "{#Stage}\{#ExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\x64\bgtv_tsf.dll"; DestDir: "{app}\tip\{#TipVer}\x64"; Flags: ignoreversion
Source: "{#Stage}\x64\bgtv_register.exe"; DestDir: "{app}\tip\{#TipVer}\x64"; Flags: ignoreversion
Source: "{#Stage}\x86\bgtv_tsf.dll"; DestDir: "{commonpf32}\BoGoTiengViet\tip\{#TipVer}\x86"; Flags: ignoreversion
Source: "{#Stage}\x86\bgtv_register.exe"; DestDir: "{commonpf32}\BoGoTiengViet\tip\{#TipVer}\x86"; Flags: ignoreversion
Source: "{#Stage}\docs\*"; DestDir: "{app}\docs"; Flags: ignoreversion recursesubdirs
; The user database is never shipped: the EXE creates it per user on first run.

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#ExeName}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#ExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#ExeName}"; Parameters: "{code:LaunchArgs}"; Description: "Mở {#BrandName}"; Flags: postinstall nowait runasoriginaluser skipifsilent

[InstallDelete]
; Older versioned TIP folders: removed when not in use (locked ones are left for the next run).
Type: filesandordirs; Name: "{app}\tip\*"
Type: filesandordirs; Name: "{commonpf32}\BoGoTiengViet\tip\*"
; Upgrade from earlier builds named "Bộ gõ tiếng Việt": old executable and Start Menu shortcut (intentional old names).
Type: files; Name: "{app}\bogotiengviet.exe"
Type: files; Name: "{autoprograms}\Bộ gõ tiếng Việt.lnk"

[UninstallDelete]
Type: filesandordirs; Name: "{app}\tip"
Type: filesandordirs; Name: "{commonpf32}\BoGoTiengViet\tip"
Type: dirifempty; Name: "{app}\tip\{#TipVer}"
Type: dirifempty; Name: "{app}\tip"
Type: dirifempty; Name: "{commonpf32}\BoGoTiengViet\tip\{#TipVer}"
Type: dirifempty; Name: "{commonpf32}\BoGoTiengViet\tip"
Type: dirifempty; Name: "{commonpf32}\BoGoTiengViet"

[Code]
const
  WM_COMMAND = $0111;

var
  RegisteredX64, RegisteredX86: Boolean;

function LaunchArgs(Param: String): String;
begin
  Result := '';
  if WizardIsTaskSelected('startup') then Result := Result + ' --set-startup';
  if WizardIsTaskSelected('addkbd') then Result := Result + ' --add-keyboard';
end;

procedure AskRunningAppToExit();
var
  W: HWND;
  I: Integer;
begin
  { Ask our own app to exit cleanly ("Thoát hoàn toàn"); never kill other applications. }
  W := FindWindowByClassName('BoGoTiengViet.Main.v1');
  if W <> 0 then begin
    PostMessage(W, WM_COMMAND, $BEEF, 0);
    for I := 1 to 30 do begin
      Sleep(100);
      if FindWindowByClassName('BoGoTiengViet.Broker.v1') = 0 then Break;
    end;
  end;
end;

function RunHelper(const Helper, Args: String): Integer;
var
  Code: Integer;
begin
  if not Exec(Helper, Args, '', SW_HIDE, ewWaitUntilTerminated, Code) then Code := -1;
  Log(Format('helper %s %s -> %d', [Helper, Args, Code]));
  Result := Code;
end;

function InitializeSetup(): Boolean;
begin
  AskRunningAppToExit();
  Result := True;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  H64, H86, D64, D86: String;
  C: Integer;
begin
  if CurStep <> ssPostInstall then Exit;
  H64 := ExpandConstant('{app}\tip\{#TipVer}\x64\bgtv_register.exe');
  D64 := ExpandConstant('{app}\tip\{#TipVer}\x64\bgtv_tsf.dll');
  H86 := ExpandConstant('{commonpf32}\BoGoTiengViet\tip\{#TipVer}\x86\bgtv_register.exe');
  D86 := ExpandConstant('{commonpf32}\BoGoTiengViet\tip\{#TipVer}\x86\bgtv_tsf.dll');
  C := RunHelper(H64, '--register --scope machine --module "' + D64 + '"');
  RegisteredX64 := C = 0;
  if RegisteredX64 then begin
    C := RunHelper(H86, '--register --scope machine --module "' + D86 + '"');
    RegisteredX86 := C = 0;
  end;
  if not (RegisteredX64 and RegisteredX86) then begin
    { Roll back what this run registered; never report a partial registration as success. }
    if RegisteredX64 then RunHelper(H64, '--unregister --scope machine');
    if RegisteredX86 then RunHelper(H86, '--unregister --scope machine');
    MsgBox('Đăng ký bộ gõ với Windows thất bại (mã ' + IntToStr(C) + '). Bộ gõ chưa dùng được; hãy chạy lại Setup với quyền quản trị. ' +
           'Chi tiết có trong log của Setup.', mbError, MB_OK);
  end;
end;

function InitializeUninstall(): Boolean;
begin
  AskRunningAppToExit();
  Result := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  DataDir: String;
begin
  if CurUninstallStep = usUninstall then begin
    { Unregister only this product's COM class / TSF profile / categories (both bitnesses). }
    RunHelper(ExpandConstant('{app}\tip\{#TipVer}\x64\bgtv_register.exe'), '--unregister --scope machine');
    RunHelper(ExpandConstant('{commonpf32}\BoGoTiengViet\tip\{#TipVer}\x86\bgtv_register.exe'), '--unregister --scope machine');
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', 'BoGoTiengViet');
  end;
  if CurUninstallStep = usPostUninstall then begin
    DataDir := ExpandConstant('{localappdata}\BoGoTiengViet');
    if DirExists(DataDir) and not UninstallSilent() then
      if MsgBox('Giữ từ điển và cài đặt để dùng lại sau (khuyến nghị)?' + #13#10#13#10 +
                'Chọn No để XÓA dữ liệu của tài khoản đang chạy trình gỡ cài đặt tại:' + #13#10 + DataDir + #13#10#13#10 +
                'Dữ liệu của các tài khoản Windows khác không bị đụng tới.', mbConfirmation, MB_YESNO or MB_DEFBUTTON1) = IDNO then
        DelTree(DataDir, True, True, True);
  end;
end;
