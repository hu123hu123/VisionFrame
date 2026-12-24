; ============================================================================
;  VisionFrame 安装包脚本（Inno Setup 6）
;
;  打包范围：项目目录下 App\ 的全部内容（含子目录）
;  输出目录：项目上级目录的 setup\  （即 ..\setup）
;  编译方式："D:\Inno Setup 6\ISCC.exe" VisionFrame.iss
;
;  说明：目标机运行 C# 脚本工具需要 .NET 9 运行时（ScriptHost 为
;  framework-dependent 发布），其余功能不依赖。
; ============================================================================

#define MyAppName        "VisionFrame"
#define MyAppVersion     "1.0"
#define MyAppPublisher   "hu123hu123"
#define MyAppURL         "https://github.com/hu123hu123/VisionFrame"
#define MyAppExeName     "VisionFrame.exe"
; SourcePath 为脚本所在目录（自带尾部反斜杠）
#define AppSourceDir     SourcePath + "App"

[Setup]
; AppId 唯一标识本安装程序，升级/卸载据此识别，不要随意更改
AppId={{A7E4B2C9-3D61-4F58-9B0E-6C2D8F1A5E73}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
VersionInfoVersion={#MyAppVersion}.0.0

; 默认安装到 Program Files\VisionFrame（需要管理员权限）
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin

; 64 位程序
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

; 输出到项目上级目录的 setup 目录（相对路径以脚本所在目录为基准）
OutputDir=..\setup
OutputBaseFilename=VisionFrame_Setup_{#MyAppVersion}
SetupIconFile=VisionFrame\icons\app.ico
UninstallDisplayIcon={app}\{#MyAppExeName}

; 压缩设置
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

; 安装/卸载时自动关闭正在运行的 VisionFrame
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\Chinese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; App 目录下的文件与子目录原样打入安装包。
; 仅排除 logs\（运行日志，程序运行时被占用，且属于运行产物，安装后由程序自行创建）。
; 如需进一步瘦身，可在 Excludes 里追加：Examples\out\*,Bin\*d.dll,Bin\platforms\*d.dll
Source: "{#AppSourceDir}\*"; DestDir: "{app}"; Excludes: "logs\*"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\卸载 {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
