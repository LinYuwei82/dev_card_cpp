# DevCard 2 NSIS 安装/卸载/静默覆盖验证（必须在 Windows 交互桌面运行）
#
# 用途：验证 devcard2.nsi 产出的安装器在真实 Windows 上的行为。
# 本脚本不会启动 DevCard 应用，避免写入真实业务数据；只做安装、文件、注册表和数据保留断言。
#
# 示例：
#   powershell -ExecutionPolicy Bypass -File packaging\windows\test_nsis_install.ps1 `
#     -SetupA C:\build\DevCard2-2.0.0-setup.exe `
#     -ExpectedVersionA 2.0.0 `
#     -SetupB C:\build\DevCard2-2.0.1-setup.exe `
#     -ExpectedVersionB 2.0.1

param(
  [Parameter(Mandatory = $true)] [string] $SetupA,
  [string] $ExpectedVersionA = "",
  [string] $SetupB = "",
  [string] $ExpectedVersionB = "",
  [string] $InstallDir = "$env:SystemDrive\nsis-test\app",
  [string] $DataDir = "$env:LOCALAPPDATA\DevCard2\data",
  [string] $ReportPath = "",
  [int] $TimeoutSeconds = 180
)

$ErrorActionPreference = "Stop"
if (-not [Environment]::Is64BitProcess) {
  throw "请在 64 位 PowerShell 中运行：注册表卸载项按 64 位视图写入/读取。"
}
if ($InstallDir -match '\s') {
  throw "InstallDir 不能包含空格：NSIS /D= 参数不接受引号，自动化测试请使用无空格路径。"
}
$checks = New-Object System.Collections.Generic.List[object]
$appId = "DevCard2.YuweiLin"
$uninstallKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\$appId"
$marker = Join-Path $DataDir "_nsis_data_marker.txt"

function Add-Check([string] $name, [bool] $ok, [string] $detail = "") {
  $checks.Add([pscustomobject]@{ name = $name; ok = $ok; detail = $detail })
  $label = if ($ok) { "PASS" } else { "FAIL" }
  Write-Host "[$label] $name $detail"
}

function Get-NormalizedVersion([string] $value) {
  if (-not $value) { return "" }
  return ($value -replace '[^0-9]', '.') -replace '\.+', '.'
}

function Wait-InstallComplete([string] $exe, [string] $arguments) {
  $proc = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -Wait
  return $proc.ExitCode
}

function Wait-Until([scriptblock] $condition, [int] $seconds) {
  $deadline = (Get-Date).AddSeconds($seconds)
  while ((Get-Date) -lt $deadline) {
    if (& $condition) { return $true }
    Start-Sleep -Milliseconds 500
  }
  return [bool](& $condition)
}

function Read-InstalledVersion {
  $exe = Join-Path $InstallDir "DevCard.exe"
  if (-not (Test-Path $exe)) { return "" }
  return (Get-Item $exe).VersionInfo.ProductVersion
}

# ---- 前置条件 -------------------------------------------------------------
Add-Check "安装包 A 存在" (Test-Path $SetupA) $SetupA
if (-not (Test-Path $SetupA)) { throw "缺少安装包 A" }

$running = Get-Process -Name "DevCard", "DevCard2" -ErrorAction SilentlyContinue
Add-Check "没有正在运行的 DevCard 进程" (-not $running)
if ($running) { throw "请先退出正在运行的 DevCard/DevCard2 进程" }

if (Test-Path $InstallDir) {
  Add-Check "安装目录预置为空" $false "$InstallDir 已存在，请换目录或先手工清理"
  throw "安装目录已存在，拒绝覆盖非测试环境"
}
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null

# ---- 安装 A ---------------------------------------------------------------
$exitA = Wait-InstallComplete $SetupA "/S /D=$InstallDir"
Add-Check "静默安装 A 退出码为 0" ($exitA -eq 0) "exit=$exitA"
Add-Check "主程序存在" (Test-Path (Join-Path $InstallDir "DevCard.exe"))
Add-Check "服务端存在" (Test-Path (Join-Path $InstallDir "devcard-server.exe"))
Add-Check "字体目录存在" (Test-Path (Join-Path $InstallDir "fonts"))
Add-Check "卸载器存在" (Test-Path (Join-Path $InstallDir "uninstall.exe"))

$reg = Get-ItemProperty -Path $uninstallKey -ErrorAction SilentlyContinue
Add-Check "卸载注册项存在" ($null -ne $reg)
if ($reg) {
  Add-Check "注册项安装目录正确" ($reg.InstallLocation -eq $InstallDir) $reg.InstallLocation
  if ($ExpectedVersionA) {
    $actual = Get-NormalizedVersion (Read-InstalledVersion)
    Add-Check "安装 A 版本匹配" ($actual.StartsWith((Get-NormalizedVersion $ExpectedVersionA))) "actual=$actual"
  }
}

# ---- 数据保留基线 ---------------------------------------------------------
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null
"nsis-preserve-check" | Set-Content -Path $marker -Encoding UTF8
$markerHash = (Get-FileHash $marker -Algorithm SHA256).Hash
Add-Check "数据标记已创建" (Test-Path $marker) $DataDir

# ---- 静默覆盖 B -----------------------------------------------------------
if ($SetupB) {
  Add-Check "安装包 B 存在" (Test-Path $SetupB) $SetupB
  $exitB = Wait-InstallComplete $SetupB "/S /D=$InstallDir"
  Add-Check "静默覆盖 B 退出码为 0" ($exitB -eq 0) "exit=$exitB"
  Add-Check "覆盖后主程序仍在" (Test-Path (Join-Path $InstallDir "DevCard.exe"))
  Add-Check "覆盖后注册项仍为单个" ($null -ne (Get-ItemProperty -Path $uninstallKey -ErrorAction SilentlyContinue))
  if ($ExpectedVersionB) {
    $actualB = Get-NormalizedVersion (Read-InstalledVersion)
    Add-Check "覆盖后版本匹配 B" ($actualB.StartsWith((Get-NormalizedVersion $ExpectedVersionB))) "actual=$actualB"
  }
  Add-Check "覆盖后数据标记未变" ((Get-FileHash $marker -Algorithm SHA256).Hash -eq $markerHash)
} else {
  Add-Check "静默覆盖 B 已提供" $false "未提供 -SetupB，跳过"
}

# ---- 静默卸载 -------------------------------------------------------------
$uninstaller = Join-Path $InstallDir "uninstall.exe"
$exitU = Wait-InstallComplete $uninstaller "/S"
Add-Check "静默卸载退出码为 0" ($exitU -eq 0) "exit=$exitU"

$removed = Wait-Until { -not (Test-Path (Join-Path $InstallDir "DevCard.exe")) } $TimeoutSeconds
Add-Check "卸载后主程序已删除" $removed
Add-Check "卸载后注册项已删除" ($null -eq (Get-ItemProperty -Path $uninstallKey -ErrorAction SilentlyContinue))
Add-Check "卸载后数据标记保留" (Test-Path $marker)
if (Test-Path $marker) {
  Add-Check "卸载后数据标记内容未变" ((Get-FileHash $marker -Algorithm SHA256).Hash -eq $markerHash)
}

# ---- 报告 -----------------------------------------------------------------
$failed = @($checks | Where-Object { -not $_.ok })
$summary = [pscustomobject]@{
  test_run_id = "nsis-" + (Get-Date -Format "yyyyMMdd-HHmmss")
  machine = $env:COMPUTERNAME
  os = [System.Environment]::OSVersion.VersionString
  setup_a = $SetupA
  setup_b = $SetupB
  install_dir = $InstallDir
  data_dir = $DataDir
  passed = ($checks.Count - $failed.Count)
  failed = $failed.Count
  checks = $checks
}
$summary | ConvertTo-Json -Depth 5 | Write-Host
if ($ReportPath) { $summary | ConvertTo-Json -Depth 5 | Set-Content -Path $ReportPath -Encoding UTF8 }

if ($failed.Count -gt 0) { exit 1 }
exit 0
