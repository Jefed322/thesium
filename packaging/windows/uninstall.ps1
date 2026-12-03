param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Thesium')
)

$ErrorActionPreference = 'Stop'

$desktop = [Environment]::GetFolderPath('Desktop')
if ($desktop) {
    $link = Join-Path $desktop 'Thesium.lnk'
    if (Test-Path $link) {
        Remove-Item -Force $link
    }
}

$startMenu = [Environment]::GetFolderPath('StartMenu')
if ($startMenu) {
    $link = Join-Path (Join-Path $startMenu 'Programs') 'Thesium.lnk'
    if (Test-Path $link) {
        Remove-Item -Force $link
    }
}

if (Test-Path $InstallDir) {
    Write-Output "Removing: $InstallDir"
    Remove-Item -Recurse -Force $InstallDir
}

Write-Output 'Thesium uninstalled.'
