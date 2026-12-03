param(
    [string]$BuildDir = (Join-Path $PSScriptRoot "..\build-verify"),
    [string]$QtBin = ""
)

$ErrorActionPreference = "Stop"

# 自动探测 Qt bin：按显式传入 > 常见盘符 > PATH 顺序，避免机器盘符漂移后失效。
if (-not $QtBin) {
    $candidates = @(
        "D:\Qt\6.8.3\mingw_64\bin",
        "G:\Qt\6.8.3\mingw_64\bin",
        "C:\Qt\6.8.3\mingw_64\bin"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath (Join-Path $candidate "windeployqt.exe")) {
            $QtBin = $candidate
            break
        }
    }
}
if (-not $QtBin) {
    $fromPath = Get-Command windeployqt.exe -ErrorAction SilentlyContinue
    if ($fromPath) { $QtBin = Split-Path $fromPath.Source -Parent }
}
if (-not $QtBin) {
    throw "Qt bin not found. Pass -QtBin <Qt bin directory>."
}
Write-Host "Using Qt bin: $QtBin"
$exe = Join-Path (Resolve-Path $BuildDir) "Thesium.exe"
if (-not (Test-Path -LiteralPath $exe)) {
    throw "Cannot find $exe. Build the project first."
}
$windeployqt = Join-Path $QtBin "windeployqt.exe"
if (-not (Test-Path -LiteralPath $windeployqt)) {
    throw "Cannot find $windeployqt. Pass -QtBin <Qt bin directory>."
}

$env:PATH = "$QtBin;$env:PATH"
& $windeployqt --release --compiler-runtime --no-translations $exe

# windeployqt only copies qwindows.dll. Tests such as paper_write_e2e run with
# QT_QPA_PLATFORM=offscreen, so the other platform plugins must be present too.
$qtRoot = Split-Path $QtBin -Parent
$platformSource = Join-Path $qtRoot "plugins\platforms"
$platformTarget = Join-Path (Split-Path $exe -Parent) "platforms"
if (Test-Path -LiteralPath $platformSource) {
    New-Item -ItemType Directory -Force -Path $platformTarget | Out-Null
    Copy-Item -Path (Join-Path $platformSource "*.dll") -Destination $platformTarget -Force
}
Write-Host "Qt runtime deployed to $(Split-Path $exe -Parent)"