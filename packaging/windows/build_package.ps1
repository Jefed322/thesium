param(
    [string]$QtBin = 'D:\Qt\6.8.3\mingw_64\bin',
    [string]$BuildDirOverride,
    [string]$Version = '5.9.3',
    [string]$CertificatePath,
    [string]$CertificatePassword,
    [string]$SignToolPath,
    [switch]$GenerateTestCert,
    [string]$CertificateThumbprint,
    [switch]$VerifyOnly,
    [switch]$DualSign,
    [string]$HashAlgorithm = 'SHA256',
    [string]$SignOutputManifest,
    [string]$DownloadUrl,
    [switch]$GenerateUpdateManifest,
    [string]$UpdateManifestPath,
    [string]$ReleaseNotes = '',
    [string]$Channel = 'stable'
)

$ErrorActionPreference = 'Stop'

$packagingDir = $PSScriptRoot
$root = Split-Path -Parent (Split-Path -Parent $packagingDir)
if ($BuildDirOverride) {
    $buildDir = $BuildDirOverride
} else {
    $buildDir = Join-Path $root 'build'
}
$exe = Join-Path $buildDir 'Thesium.exe'

if (-not (Test-Path $exe)) {
    throw "Build output not found: $exe"
}

$stage = Join-Path $packagingDir 'stage\Thesium'
if (Test-Path $stage) {
    Remove-Item -Recurse -Force $stage
}
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Copy-Item -Force $exe (Join-Path $stage 'Thesium.exe')

# v4.1: include the real-backend connectivity verification tool when available.
$verifyExe = Join-Path $buildDir 'paperstudio_verify.exe'
if (Test-Path $verifyExe) {
    Copy-Item -Force $verifyExe (Join-Path $stage 'paperstudio_verify.exe')
}

$windeployqt = Join-Path $QtBin 'windeployqt.exe'
if (-not (Test-Path $windeployqt)) {
    throw "windeployqt not found: $windeployqt"
}
$previousPreference = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
& $windeployqt --no-translations --no-system-d3d-compiler --no-opengl-sw (Join-Path $stage 'Thesium.exe')
$ErrorActionPreference = $previousPreference
if ($LASTEXITCODE -ne 0) {
    throw "windeployqt failed with exit code $LASTEXITCODE"
}

$tectonicSource = Join-Path $root 'tools\tectonic\msvc\tectonic.exe'
if (Test-Path $tectonicSource) {
    $tectonicStageDir = Join-Path $stage 'tools\tectonic\msvc'
    New-Item -ItemType Directory -Path $tectonicStageDir -Force | Out-Null
    Copy-Item -Force $tectonicSource (Join-Path $tectonicStageDir 'tectonic.exe')
}

# v5.3: pandoc 便携版（Word 互转），windeployqt 不会自动携带
$pandocSource = Join-Path $root 'tools\pandoc\windows'
if (Test-Path (Join-Path $pandocSource 'pandoc.exe')) {
    $pandocStageDir = Join-Path $stage 'tools\pandoc\windows'
    New-Item -ItemType Directory -Path $pandocStageDir -Force | Out-Null
    Copy-Item -Force (Join-Path $pandocSource 'pandoc.exe') (Join-Path $pandocStageDir 'pandoc.exe')
    foreach ($lic in @('LICENSE.pandoc.txt', 'LICENSE.pandoc.rtf')) {
        $licSource = Join-Path $pandocSource $lic
        if (Test-Path $licSource) { Copy-Item -Force $licSource (Join-Path $pandocStageDir $lic) }
    }
}

$docsStage = Join-Path $stage 'docs'
New-Item -ItemType Directory -Path $docsStage -Force | Out-Null
foreach ($name in @('LICENSE', 'THIRD_PARTY_LICENSES.md', 'README.md',
                    'MVP_REPORT.md', 'V1_REPORT.md', 'V2_REPORT.md', 'V21_REPORT.md',
                    'V3_REPORT.md', 'V4_REPORT.md', 'V41_REPORT.md', 'V50_REPORT.md',
                    'QA_ACCEPTANCE_CHECKLIST.md', 'TRIAL_GUIDE.md',
                    'TRIAL_FEEDBACK_TEMPLATE.md', 'CROSS_PLATFORM.md', 'CHANGELOG.md')) {
    $source = Join-Path $root $name
    if (Test-Path $source) {
        Copy-Item -Force $source (Join-Path $docsStage $name)
    }
}

# Brand logo: keep README's relative image path valid inside the package docs.
$logoSource = Join-Path $root 'resources\icons\paperstudio-256.png'
$logoDocsDir = Join-Path $docsStage 'resources\icons'
if (Test-Path $logoSource) {
    New-Item -ItemType Directory -Path $logoDocsDir -Force | Out-Null
    Copy-Item -Force $logoSource (Join-Path $logoDocsDir 'paperstudio-256.png')
}

$versionFile = Join-Path $stage 'VERSION.txt'
Set-Content -Path $versionFile -Encoding ASCII -Value "Thesium $Version"

Copy-Item -Force (Join-Path $packagingDir 'install.ps1') (Join-Path $stage 'install.ps1')
Copy-Item -Force (Join-Path $packagingDir 'uninstall.ps1') (Join-Path $stage 'uninstall.ps1')
Copy-Item -Force (Join-Path $packagingDir 'sign.ps1') (Join-Path $stage 'sign.ps1')
Copy-Item -Force (Join-Path $packagingDir 'README.md') (Join-Path $docsStage 'PACKAGING_README.md')

# Optional Authenticode signing: call sign.ps1 when a certificate or verification is requested.
if ($CertificatePath -or $CertificateThumbprint -or $GenerateTestCert -or $VerifyOnly) {
    $signScript = Join-Path $packagingDir 'sign.ps1'
    $signArgs = @('-TargetDir', $stage)
    if ($CertificatePath) { $signArgs += @('-CertificatePath', $CertificatePath) }
    if ($CertificatePassword) { $signArgs += @('-CertificatePassword', $CertificatePassword) }
    if ($CertificateThumbprint) { $signArgs += @('-CertificateThumbprint', $CertificateThumbprint) }
    if ($SignToolPath) { $signArgs += @('-SignToolPath', $SignToolPath) }
    if ($GenerateTestCert) { $signArgs += '-GenerateTestCert' }
    if ($VerifyOnly) { $signArgs += '-VerifyOnly' }
    if ($DualSign) { $signArgs += '-DualSign' }
    if ($HashAlgorithm) { $signArgs += @('-HashAlgorithm', $HashAlgorithm) }
    if ($SignOutputManifest) { $signArgs += @('-OutputManifest', $SignOutputManifest) }
    & $signScript @signArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Signing step failed with exit code $LASTEXITCODE"
    }
}

$zip = Join-Path $packagingDir "Thesium-$Version-portable.zip"
if (Test-Path $zip) {
    Remove-Item -Force $zip
}
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip

Write-Output "Package created: $zip"

# Optional auto-update manifest: hashes and metadata for the freshly built ZIP.
if ($GenerateUpdateManifest) {
    if (-not $DownloadUrl) {
        throw "-DownloadUrl is required when -GenerateUpdateManifest is set."
    }
    $manifestScript = Join-Path $packagingDir 'generate_update_manifest.ps1'
    $manifestPath = $UpdateManifestPath
    if (-not $manifestPath) {
        $manifestPath = Join-Path $packagingDir 'update-manifest.json'
    }
    & $manifestScript -ZipPath $zip -Version $Version -DownloadUrl $DownloadUrl `
        -OutputPath $manifestPath -Channel $Channel -ReleaseNotes $ReleaseNotes
    if ($LASTEXITCODE -ne 0) {
        throw "Update manifest generation failed with exit code $LASTEXITCODE"
    }
}
