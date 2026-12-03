param(
    [string]$SourceDir = $PSScriptRoot,
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Thesium')
)

$ErrorActionPreference = 'Stop'

$sourceExe = Join-Path $SourceDir 'Thesium.exe'
if (-not (Test-Path $sourceExe)) {
    throw "Thesium.exe not found in: $SourceDir"
}

New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
Copy-Item -Recurse -Force (Join-Path $SourceDir '*') $InstallDir

$shell = New-Object -ComObject WScript.Shell
$target = Join-Path $InstallDir 'Thesium.exe'

$desktop = [Environment]::GetFolderPath('Desktop')
if ($desktop) {
    $shortcut = $shell.CreateShortcut((Join-Path $desktop 'Thesium.lnk'))
    $shortcut.TargetPath = $target
    $shortcut.WorkingDirectory = $InstallDir
    $shortcut.Description = 'Thesium thesis editor'
    $shortcut.Save()
}

$startMenu = [Environment]::GetFolderPath('StartMenu')
if ($startMenu) {
    $programs = Join-Path $startMenu 'Programs'
    if (-not (Test-Path $programs)) {
        New-Item -ItemType Directory -Path $programs -Force | Out-Null
    }
    $shortcut = $shell.CreateShortcut((Join-Path $programs 'Thesium.lnk'))
    $shortcut.TargetPath = $target
    $shortcut.WorkingDirectory = $InstallDir
    $shortcut.Description = 'Thesium thesis editor'
    $shortcut.Save()
}

Write-Output "Installed to: $InstallDir"
