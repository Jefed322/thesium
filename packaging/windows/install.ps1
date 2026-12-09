param(
    [string]$SourceDir = $PSScriptRoot,
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Thesium'),
    # 6.1.2：默认登记 .tex 关联；用 -NoAssociateTex 跳过。
    [switch]$NoAssociateTex,
    [switch]$NoShortcuts
)

$ErrorActionPreference = 'Stop'

$sourceExe = Join-Path $SourceDir 'Thesium.exe'
if (-not (Test-Path $sourceExe)) {
    throw "Thesium.exe not found in: $SourceDir"
}

New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
Copy-Item -Recurse -Force (Join-Path $SourceDir '*') $InstallDir

$target = Join-Path $InstallDir 'Thesium.exe'
$version = '6.1.3'
$versionFile = Join-Path $InstallDir 'VERSION.txt'
if (Test-Path $versionFile) {
    $text = Get-Content $versionFile -Raw -ErrorAction SilentlyContinue
    if ($text -match '(\d+\.\d+\.\d+)') { $version = $Matches[1] }
}

if (-not $NoShortcuts) {
    $shell = New-Object -ComObject WScript.Shell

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
}

# ---------------------------------------------------------------- 卸载注册
# 写 HKCU，无需管理员权限；「设置 → 应用」里能看到并卸载。
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Thesium'
New-Item -Path $uninstallKey -Force | Out-Null

$sizeKb = 0
try {
    $bytes = (Get-ChildItem -Recurse -File $InstallDir | Measure-Object -Property Length -Sum).Sum
    if ($bytes) { $sizeKb = [int]($bytes / 1KB) }
} catch { $sizeKb = 0 }

$uninstallCmd = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$InstallDir\uninstall.ps1`" -InstallDir `"$InstallDir`""
Set-ItemProperty -Path $uninstallKey -Name 'DisplayName' -Value 'Thesium'
Set-ItemProperty -Path $uninstallKey -Name 'DisplayVersion' -Value $version
Set-ItemProperty -Path $uninstallKey -Name 'DisplayIcon' -Value $target
Set-ItemProperty -Path $uninstallKey -Name 'Publisher' -Value 'Thesium'
Set-ItemProperty -Path $uninstallKey -Name 'InstallLocation' -Value $InstallDir
Set-ItemProperty -Path $uninstallKey -Name 'UninstallString' -Value $uninstallCmd
Set-ItemProperty -Path $uninstallKey -Name 'QuietUninstallString' -Value $uninstallCmd
Set-ItemProperty -Path $uninstallKey -Name 'InstallDate' -Value (Get-Date -Format 'yyyyMMdd')
New-ItemProperty -Path $uninstallKey -Name 'NoModify' -Value 1 -PropertyType DWord -Force | Out-Null
New-ItemProperty -Path $uninstallKey -Name 'NoRepair' -Value 1 -PropertyType DWord -Force | Out-Null
if ($sizeKb -gt 0) {
    New-ItemProperty -Path $uninstallKey -Name 'EstimatedSize' -Value $sizeKb -PropertyType DWord -Force | Out-Null
}

# ---------------------------------------------------------------- .tex 关联
if (-not $NoAssociateTex) {
    $progId = 'Thesium.TeX'
    $progKey = "HKCU:\Software\Classes\$progId"
    New-Item -Path "$progKey\shell\open\command" -Force | Out-Null
    New-Item -Path "$progKey\DefaultIcon" -Force | Out-Null
    Set-ItemProperty -Path $progKey -Name '(default)' -Value 'LaTeX document (Thesium)'
    Set-ItemProperty -Path "$progKey\shell\open\command" -Name '(default)' -Value "`"$target`" `"%1`""
    Set-ItemProperty -Path "$progKey\DefaultIcon" -Name '(default)' -Value "$target,0"

    # .tex 只在尚未被其他程序占用时接管，避免抢走 TeX Live / TeXstudio 的关联。
    $texKey = 'HKCU:\Software\Classes\.tex'
    $existing = $null
    if (Test-Path $texKey) {
        $existing = (Get-ItemProperty -Path $texKey -Name '(default)' -ErrorAction SilentlyContinue).'(default)'
    }
    if ([string]::IsNullOrWhiteSpace($existing) -or $existing -eq $progId) {
        New-Item -Path $texKey -Force | Out-Null
        Set-ItemProperty -Path $texKey -Name '(default)' -Value $progId
    } else {
        Write-Output "Kept existing .tex association: '$existing' (switch it in Default Apps if needed)."
    }

    # 「打开方式」列表里也放一份。
    $openWith = 'HKCU:\Software\Classes\.tex\OpenWithProgids'
    New-Item -Path $openWith -Force | Out-Null
    New-ItemProperty -Path $openWith -Name $progId -Value '' -PropertyType String -Force | Out-Null

    if (-not ('Thesium.ShellNotify' -as [type])) {
        Add-Type -Namespace Thesium -Name ShellNotify -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("shell32.dll")]
public static extern void SHChangeNotify(int eventId, int flags, System.IntPtr item1, System.IntPtr item2);
'@
    }
    [Thesium.ShellNotify]::SHChangeNotify(0x08000000, 0x0000, [IntPtr]::Zero, [IntPtr]::Zero)
}

Write-Output "Installed to: $InstallDir"
Write-Output "Version: $version"
Write-Output 'Uninstall entry: Settings -> Apps -> Thesium'
