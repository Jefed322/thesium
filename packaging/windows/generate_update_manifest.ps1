<#
.SYNOPSIS
    Generate the auto-update manifest JSON for a PaperStudio release package.

.DESCRIPTION
    Reads the release ZIP, computes its SHA-256 and size, and writes a UTF-8 JSON
    manifest consumable by paper::update::UpdateInfo::fromJson.
    PowerShell 5.1 compatible (uses ConvertTo-Json).

.PARAMETER ZipPath
    Path to the packaged release ZIP.

.PARAMETER Version
    Release version, e.g. 4.0.0.

.PARAMETER DownloadUrl
    Public HTTPS URL from which the ZIP can be downloaded.

.PARAMETER OutputPath
    Destination JSON path, default packaging/windows/update-manifest.json.

.PARAMETER ReleaseNotes
    Optional release notes / changelog text.

.PARAMETER Channel
    Update channel, default 'stable'.

.EXAMPLE
    .\generate_update_manifest.ps1 -ZipPath .\PaperStudio-4.0.0-portable.zip `
        -Version 4.0.0 -DownloadUrl "https://example.com/PaperStudio-4.0.0-portable.zip" `
        -ReleaseNotes "v4 features" -OutputPath .\update-manifest.json
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$ZipPath,
    [Parameter(Mandatory = $true)]
    [string]$Version,
    [Parameter(Mandatory = $true)]
    [string]$DownloadUrl,
    [string]$OutputPath = (Join-Path $PSScriptRoot 'update-manifest.json'),
    [string]$ReleaseNotes = '',
    [string]$Channel = 'stable'
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $ZipPath -PathType Leaf)) {
    throw "Release zip not found: $ZipPath"
}

$resolvedZip = (Resolve-Path -LiteralPath $ZipPath).Path
$hash = (Get-FileHash -LiteralPath $resolvedZip -Algorithm SHA256).Hash.ToLowerInvariant()
$size = (Get-Item -LiteralPath $resolvedZip).Length
$releaseDate = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')

$manifest = [ordered]@{
    version = $Version
    channel = $Channel
    releaseDate = $releaseDate
    downloadUrl = $DownloadUrl
    sha256 = $hash
    size = [long]$size
    notes = $ReleaseNotes
}

$json = $manifest | ConvertTo-Json -Depth 4
$parent = Split-Path -Parent $OutputPath
if ($parent -and -not (Test-Path -LiteralPath $parent)) {
    New-Item -ItemType Directory -Path $parent -Force | Out-Null
}
# Write UTF-8 without BOM so the JSON can be consumed directly by Qt / curl.
$utf8NoBom = New-Object -TypeName System.Text.UTF8Encoding -ArgumentList @($false)
[System.IO.File]::WriteAllText($OutputPath, $json, $utf8NoBom)

Write-Output "Update manifest written: $OutputPath"
Write-Output "  version=$Version channel=$Channel sha256=$hash size=$size"
