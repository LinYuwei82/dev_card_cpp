; DevCard 2.x Windows NSIS 安装脚本
;
; 编译（macOS/Linux/Windows 均可，需 makensis >= 3.08）：
;   LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 \
;   makensis -INPUTCHARSET UTF8 \
;            -DAPP_VERSION=<VERSION.txt> \
;            -DSOURCE_ROOT=<已构建的 win64 负载目录> \
;            -DOUTPUT_DIR=<输出目录> \
;            packaging/windows/devcard2.nsi
;
; macOS 注意：locale 不是 UTF-8 时，makensis 会把中文判为 “Bad text encoding”；
; 必须显式设置 LANG/LC_ALL 并传 -INPUTCHARSET UTF8。脚本本身保存为 UTF-8 BOM。
;
; 设计边界：
;   - 每用户安装，不弹 UAC，不注册系统服务；
;   - 程序目录 %LOCALAPPDATA%\Programs\DevCard2；
;   - 数据目录 %LOCALAPPDATA%\DevCard2\data 由应用创建，安装器和卸载器都不触碰；
;   - 单文件 ≤500 行，只负责安装/卸载/静默覆盖，不实现更新策略（更新由 Fenestra ApplyStrategy 负责）。

Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"

; ---- 必填参数 -------------------------------------------------------------
!ifndef APP_VERSION
  !error "必须传入 -DAPP_VERSION=<semver>（唯一真值是仓库根 VERSION.txt）"
!endif
!ifndef SOURCE_ROOT
  !error "必须传入 -DSOURCE_ROOT=<win64 负载目录>"
!endif

; ---- 可覆盖的 2.x 身份默认值（阶段 0 冻结后改这里） -----------------------
!ifndef PRODUCT_NAME
  !define PRODUCT_NAME "DevCard 2"
!endif
!ifndef APP_ID
  !define PRODUCT_ID "DevCard2.YuweiLin"
!endif
!ifndef APP_EXE
  !define APP_EXE "DevCard.exe"
!endif
!ifndef SERVER_EXE
  !define SERVER_EXE "devcard-server.exe"
!endif
!ifndef INSTALL_SUBDIR
  !define INSTALL_SUBDIR "Programs\DevCard2"
!endif
!ifndef OUTPUT_DIR
  !define OUTPUT_DIR "..\..\dist"
!endif

!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${PRODUCT_ID}"
!define WEBVIEW2_KEY "Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
!define WEBVIEW2_URL "https://go.microsoft.com/fwlink/p/?LinkId=2124703"

Name "${PRODUCT_NAME}"
OutFile "${OUTPUT_DIR}/DevCard2-${APP_VERSION}-setup.exe"
InstallDir "$LOCALAPPDATA\${INSTALL_SUBDIR}"
InstallDirRegKey HKCU "${UNINST_KEY}" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 32
ShowInstDetails show
ShowUninstDetails show
BrandingText "${PRODUCT_NAME} ${APP_VERSION}"

VIProductVersion "${APP_VERSION}.0"
VIAddVersionKey "ProductName" "${PRODUCT_NAME}"
VIAddVersionKey "FileDescription" "${PRODUCT_NAME} 安装程序"
VIAddVersionKey "FileVersion" "${APP_VERSION}"
VIAddVersionKey "ProductVersion" "${APP_VERSION}"
VIAddVersionKey "LegalCopyright" "YuweiLin"

!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_NOAUTOCLOSE
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"

; ---- 前置检查 -------------------------------------------------------------
Function CheckWebView2
  SetRegView 32
  ReadRegStr $0 HKLM "${WEBVIEW2_KEY}" "pv"
  SetRegView 64
  StrCmp $0 "" 0 found
  ReadRegStr $0 HKLM "${WEBVIEW2_KEY}" "pv"
  StrCmp $0 "" 0 found
  ReadRegStr $0 HKCU "${WEBVIEW2_KEY}" "pv"
  StrCmp $0 "" 0 found
  IfSilent silent
  MessageBox MB_ICONEXCLAMATION|MB_OK \
    "未检测到 Microsoft Edge WebView2 Runtime。$\r$\n\
     应用可能无法启动，请安装后重试：$\r$\n${WEBVIEW2_URL}"
  Goto found
silent:
  DetailPrint "警告：未检测到 WebView2 Runtime，静默安装继续。"
found:
FunctionEnd

; 检测目标 EXE 是否被占用；NSIS 无插件，用追加打开做最小探测。
; 返回 0=可写，1=被占用。
Function CheckExeLock
  StrCpy $1 "0"
  IfFileExists "$INSTDIR\${APP_EXE}" 0 done
  ClearErrors
  FileOpen $0 "$INSTDIR\${APP_EXE}" a
  IfErrors locked
  FileClose $0
  Goto done
locked:
  StrCpy $1 "1"
done:
FunctionEnd

Function .onInit
  Call CheckWebView2
FunctionEnd

; ---- 安装 -----------------------------------------------------------------
Section "主程序（必需）" SEC_MAIN
  SectionIn RO
  SetOutPath "$INSTDIR"

  Call CheckExeLock
  StrCmp $1 "1" 0 writable
  IfSilent silent_locked
  MessageBox MB_ICONSTOP|MB_OK \
    "${PRODUCT_NAME} 正在运行。请先退出应用，再重新运行安装程序。"
  Abort
silent_locked:
  DetailPrint "错误：${APP_EXE} 正在运行，静默安装中止。"
  SetErrorLevel 2
  Abort

writable:
  ; 负载必须来自同一次构建；缺失文件时编译期即失败，不做静默跳过。
  File /r "${SOURCE_ROOT}/*.*"

  WriteUninstaller "$INSTDIR\uninstall.exe"

  SetRegView 64
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "${PRODUCT_NAME}"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "YuweiLin"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1

  CreateDirectory "$SMPROGRAMS\${PRODUCT_NAME}"
  CreateShortCut "$SMPROGRAMS\${PRODUCT_NAME}\${PRODUCT_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  CreateShortCut "$SMPROGRAMS\${PRODUCT_NAME}\卸载 ${PRODUCT_NAME}.lnk" "$INSTDIR\uninstall.exe"

  ; 静默更新由 Fenestra 安装策略拉起时传 /RELAUNCH=1，安装完成后重启应用。
  ${GetParameters} $R0
  ${GetOptions} $R0 "/RELAUNCH=" $R1
  StrCmp $R1 "1" 0 no_relaunch
  Exec '"$INSTDIR\${APP_EXE}"'
no_relaunch:
SectionEnd

Section "桌面快捷方式" SEC_DESKTOP
  CreateShortCut "$DESKTOP\${PRODUCT_NAME}.lnk" "$INSTDIR\${APP_EXE}"
SectionEnd

; ---- 卸载 -----------------------------------------------------------------
Section "Uninstall"
  Delete "$SMPROGRAMS\${PRODUCT_NAME}\${PRODUCT_NAME}.lnk"
  Delete "$SMPROGRAMS\${PRODUCT_NAME}\卸载 ${PRODUCT_NAME}.lnk"
  RMDir "$SMPROGRAMS\${PRODUCT_NAME}"
  Delete "$DESKTOP\${PRODUCT_NAME}.lnk"

  ; 只删安装器自己写入的程序文件；未知文件保留，数据目录不在 $INSTDIR 内。
  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\${SERVER_EXE}"
  Delete "$INSTDIR\VERSION.txt"
  RMDir /r "$INSTDIR\fonts"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  SetRegView 64
  DeleteRegKey HKCU "${UNINST_KEY}"

  IfSilent done
  MessageBox MB_ICONINFORMATION|MB_OK \
    "程序已卸载。$\r$\n台账数据仍保留在：$\r$\n$LOCALAPPDATA\DevCard2\data"
done:
SectionEnd
