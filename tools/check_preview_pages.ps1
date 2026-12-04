<#
.SYNOPSIS
  自动检查 PDF 预览页码是否正确：标签、内部页码、视口顶部实际页面必须一致。

.DESCRIPTION
  1. 增量编译 preview_page_check / pdf_continuous_gui 两个 QtTest 目标；
  2. 运行 ctest，覆盖：载入首页、手动滚动、载入后立即跳页、隐藏面板载入后显示、
     分屏重挂载、重新编译重载、缩放、以及可选的真实 PDF；
  3. 输出 PASS/FAIL，并把结果写入 qa-real/preview_page_check.json。

.PARAMETER BuildDir
  已配置的 CMake 构建目录，默认仓库根目录下的 build-current。

.PARAMETER PdfPath
  可选。传入真实的 main.pdf，检查真实文档的页码一致性。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\check_preview_pages.ps1
  powershell -ExecutionPolicy Bypass -File tools\check_preview_pages.ps1 -PdfPath .\paper-template\main.pdf
#>
param(
    [string]$BuildDir = "",
    [string]$PdfPath = ""
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $RepoRoot "build-current"
}

function Find-Executable {
    param([string]$Name, [string[]]$Hints)
    foreach ($hint in $Hints) {
        if ([string]::IsNullOrWhiteSpace($hint)) { continue }
        if (Test-Path -LiteralPath $hint) { return $hint }
    }
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return ""
}

$cmake = Find-Executable -Name "cmake" -Hints @(
    (Join-Path $RepoRoot "..\2026-11-27-10-14-01\qt-toolchain\Tools\CMake_64\bin\cmake.exe"),
    "D:\软件\WorkBuddy\resources\vendor\python\Scripts\cmake.exe",
    "C:\Program Files\CMake\bin\cmake.exe"
)
if ([string]::IsNullOrEmpty($cmake)) {
    Write-Error "找不到 cmake.exe，请先安装 CMake 或用 -BuildDir 指向已配置构建目录。"
}

# 从 CMakeCache 推导 Qt/bin 与工具链路径，保证测试进程能加载 Qt DLL。
$qtBin = ""
$compilerBin = ""
$cachePath = Join-Path $BuildDir "CMakeCache.txt"
if (Test-Path -LiteralPath $cachePath) {
    foreach ($line in (Get-Content -LiteralPath $cachePath)) {
        if ($line -match '^Qt6_DIR:.*=(.*)$') {
            $qtRoot = ($Matches[1] -replace '/', '\')
            $dir = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $qtRoot))
            $qtBin = Join-Path $dir "bin"
        }
        if ($line -match '^CMAKE_CXX_COMPILER:.*=(.*)$') {
            $compilerBin = Split-Path -Parent ($Matches[1] -replace '/', '\')
        }
    }
}
foreach ($p in @($qtBin, $compilerBin)) {
    if (-not [string]::IsNullOrEmpty($p) -and (Test-Path -LiteralPath $p)) {
        $env:PATH = "$p;$env:PATH"
    }
}
$env:QT_QPA_PLATFORM = "offscreen"

# 外部 PDF 校验：测试程序通过该环境变量读取用户提供的真实文档。
if (-not [string]::IsNullOrWhiteSpace($PdfPath)) {
    if (-not (Test-Path -LiteralPath $PdfPath)) {
        Write-Error "找不到 PDF：$PdfPath"
    }
    $env:THESIUM_PREVIEW_CHECK_PDF = (Resolve-Path -LiteralPath $PdfPath).Path
} else {
    $env:THESIUM_PREVIEW_CHECK_PDF = ""
}

Write-Host "[1/2] 编译预览页码检查目标…" -ForegroundColor Cyan
& $cmake --build $BuildDir --target test_preview_page_check test_pdf_continuous_gui
if ($LASTEXITCODE -ne 0) {
    Write-Host "FAIL：编译失败（exit=$LASTEXITCODE）" -ForegroundColor Red; exit $LASTEXITCODE
}

Write-Host "[2/2] 运行页码一致性回归…" -ForegroundColor Cyan
$ctest = Join-Path (Split-Path -Parent $cmake) "ctest.exe"
if (-not (Test-Path -LiteralPath $ctest)) { $ctest = "ctest" }
& $ctest --test-dir $BuildDir -R "^(preview_page_check|pdf_continuous_gui)$" --output-on-failure
$exitCode = $LASTEXITCODE

$qaDir = Join-Path $RepoRoot "qa-real"
if (-not (Test-Path -LiteralPath $qaDir)) { New-Item -ItemType Directory -Path $qaDir | Out-Null }
$report = [ordered]@{
    time       = [DateTime]::Now.ToString("o")
    pdf        = $env:THESIUM_PREVIEW_CHECK_PDF
    tests      = @("preview_page_check", "pdf_continuous_gui")
    exitCode   = $exitCode
    passed     = ($exitCode -eq 0)
}
$report | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $qaDir "preview_page_check.json") -Encoding UTF8

if ($exitCode -eq 0) {
    Write-Host "PASS：预览页码与视口实际页面一致。" -ForegroundColor Green
} else {
    Write-Host "FAIL：预览页码检查未通过，详见上方 ctest 输出。" -ForegroundColor Red
}
exit $exitCode
