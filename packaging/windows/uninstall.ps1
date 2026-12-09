param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Thesium'),
    # 默认保留用户数据（%APPDATA%\Thesium）；-PurgeUserData 连配置与缓存一起删。
    [switch]$PurgeUserData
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

# 卸载注册项
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Thesium'
if (Test-Path $uninstallKey) {
    Remove-Item -Recurse -Force $uninstallKey
}

# 文件关联：只清理确实指向本程序的 ProgID 与 .tex 默认值。
$progId = 'Thesium.TeX'
$texKey = 'HKCU:\Software\Classes\.tex'
$openWith = "$texKey\OpenWithProgids"
if (Test-Path $openWith) {
    $prop = Get-ItemProperty -Path $openWith -Name $progId -ErrorAction SilentlyContinue
    if ($null -ne $prop) {
        Remove-ItemProperty -Path $openWith -Name $progId -Force
    }
}
if (Test-Path $texKey) {
    $current = (Get-ItemProperty -Path $texKey -Name '(default)' -ErrorAction SilentlyContinue).'(default)'
    if ($current -eq $progId) {
        # 默认值用 Remove-ItemProperty 删不掉，必须走 .NET 的 DeleteValue('')。
        $regKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\Classes\.tex', $true)
        if ($regKey) {
            try { $regKey.DeleteValue('', $false) } catch { }
            $regKey.Close()
        }
    }
}
if (Test-Path "HKCU:\Software\Classes\$progId") {
    Remove-Item -Recurse -Force "HKCU:\Software\Classes\$progId"
}

if (Test-Path $InstallDir) {
    Write-Output "Removing: $InstallDir"
    Remove-Item -Recurse -Force $InstallDir
}

if ($PurgeUserData) {
    $dataDir = Join-Path $env:APPDATA 'Thesium'
    if (Test-Path $dataDir) {
        Write-Output "Removing user data: $dataDir"
        Remove-Item -Recurse -Force $dataDir
    }
}

Write-Output 'Thesium uninstalled.'
