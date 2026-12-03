<#
.SYNOPSIS
    Authenticode signing for PaperStudio executables and DLLs (PowerShell 5.1 compatible).

.DESCRIPTION
    Certificate selection order:
      1) -CertificateThumbprint : load a certificate from CurrentUser\My (or LocalMachine\My).
      2) -CertificatePath       : load a PFX file, optionally with -CertificatePassword.
      3) -GenerateTestCert      : create a self-signed test certificate (NOT TRUSTED).

    Signing backend:
      - If signtool.exe is available it is used (SHA256 + RFC3161 timestamp;
        with -DualSign a SHA1 signature is applied first and SHA256 is appended with /as).
      - Otherwise, when a certificate object with a private key is available,
        Set-AuthenticodeSignature is used as a fallback.

    Verification:
      - -VerifyOnly verifies existing signatures without signing.
      - Get-AuthenticodeSignature is the primary verification source.
      - A self-signed certificate may produce "signature present but untrusted"; this is
        reported and accepted. Any other verification failure throws.

    Optional -OutputManifest writes a UTF-8 JSON manifest of every exe/dll with
    relative path, SHA256, size and signature details.

.PARAMETER TargetDir
    Staged directory, default packaging/windows/stage/PaperStudio.

.PARAMETER CertificateThumbprint
    SHA-1 thumbprint of a code signing certificate in CurrentUser\My or LocalMachine\My.

.PARAMETER CertificatePath
    PFX certificate path. Ignored when -CertificateThumbprint is supplied.

.PARAMETER CertificatePassword
    PFX password.

.PARAMETER SignToolPath
    Explicit signtool.exe path; otherwise auto-detected in Windows Kits 10.

.PARAMETER GenerateTestCert
    Generate and install a self-signed test certificate (local testing only).

.PARAMETER TimestampUrl
    RFC 3161 timestamp server, default DigiCert.

.PARAMETER VerifyOnly
    Only verify existing signatures; no certificate is required.

.PARAMETER DualSign
    Apply SHA1 then append SHA256 (signtool backend only).

.PARAMETER HashAlgorithm
    Hash algorithm for the Set-AuthenticodeSignature fallback (default SHA256).

.PARAMETER OutputManifest
    Optional path for the JSON signing manifest.

.EXAMPLE
    .\sign.ps1 -CertificateThumbprint A1B2C3... -OutputManifest signed.json
    .\sign.ps1 -CertificatePath D:\certs\paperstudio.pfx -CertificatePassword "secret" -DualSign
    .\sign.ps1 -VerifyOnly
    .\sign.ps1 -GenerateTestCert
#>
param(
    [string]$TargetDir = (Join-Path $PSScriptRoot 'stage\PaperStudio'),
    [string]$CertificatePath,
    [string]$CertificatePassword,
    [string]$SignToolPath,
    [switch]$GenerateTestCert,
    [string]$TimestampUrl = 'http://timestamp.digicert.com',
    [string]$CertificateThumbprint,
    [switch]$VerifyOnly,
    [switch]$DualSign,
    [string]$HashAlgorithm = 'SHA256',
    [string]$OutputManifest
)

$ErrorActionPreference = 'Stop'

function Find-SignTool {
    param([string]$Explicit)
    if ($Explicit -and (Test-Path -LiteralPath $Explicit)) { return $Explicit }
    $kitRoot = 'C:\Program Files (x86)\Windows Kits\10\bin'
    if (Test-Path -LiteralPath $kitRoot) {
        $candidates = Get-ChildItem -Path $kitRoot -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\' } |
            Sort-Object FullName -Descending
        if ($candidates) { return $candidates[0].FullName }
    }
    return $null
}

function Normalize-Thumbprint {
    param([string]$Value)
    if (-not $Value) { return '' }
    $hex = $Value -replace '[^0-9a-fA-F]', ''
    return $hex.ToUpperInvariant()
}

function Test-IsSelfSignedCert {
    param($Certificate)
    if (-not $Certificate) { return $false }
    # Certificates copied from the UI often contain invisible Unicode characters,
    # so compare only after removing them.
    $subject = (($Certificate.Subject) -replace '[^\x20-\x7E]', '')
    $issuer = (($Certificate.Issuer) -replace '[^\x20-\x7E]', '')
    return [string]::Equals($subject, $issuer, [System.StringComparison]::OrdinalIgnoreCase)
}

function Get-SignatureState {
    param([System.IO.FileInfo]$File)
    $state = [ordered]@{
        signed = $false
        status = 'NotSigned'
        selfSigned = $false
        signer = ''
        thumbprint = ''
    }
    try {
        $sig = Get-AuthenticodeSignature -LiteralPath $File.FullName -ErrorAction Stop
        if ($sig) {
            $state.status = [string]$sig.Status
            # UnknownError on a non-PE file must not be mistaken for a signature.
            $signedStates = @(
                [System.Management.Automation.SignatureStatus]::Valid,
                [System.Management.Automation.SignatureStatus]::NotTrusted,
                [System.Management.Automation.SignatureStatus]::HashMismatch
            )
            $state.signed = ($signedStates -contains $sig.Status) -or ($null -ne $sig.SignerCertificate)
            if ($sig.SignerCertificate) {
                $state.signer = [string]$sig.SignerCertificate.Subject
                $state.thumbprint = [string]$sig.SignerCertificate.Thumbprint
                $state.selfSigned = (Test-IsSelfSignedCert -Certificate $sig.SignerCertificate)
            }
        }
    } catch {
        $state.status = 'Error: ' + $_.Exception.Message
    }
    return $state
}

function Write-SignManifest {
    param(
        [string]$Path,
        [System.IO.FileInfo[]]$Files,
        [string]$Root
    )
    if (-not $Path) { return }
    $entries = @()
    foreach ($file in $Files) {
        $state = Get-SignatureState -File $file
        $relative = $file.FullName.Substring($Root.Length).TrimStart([char[]]@('\', '/'))
        $entries += [ordered]@{
            path = $relative
            sha256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            size = [long]$file.Length
            signed = [bool]$state.signed
            status = [string]$state.status
            signer = [string]$state.signer
            thumbprint = [string]$state.thumbprint
            time = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
        }
    }
    $payload = [ordered]@{
        generatedAt = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
        files = $entries
    }
    $json = $payload | ConvertTo-Json -Depth 6
    $parent = Split-Path -Parent $Path
    if ($parent -and -not (Test-Path -LiteralPath $parent)) {
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
    }
    $utf8NoBom = New-Object -TypeName System.Text.UTF8Encoding -ArgumentList @($false)
    [System.IO.File]::WriteAllText($Path, $json, $utf8NoBom)
    Write-Output "Signature manifest written: $Path"
}

if (-not (Test-Path -LiteralPath $TargetDir)) {
    throw "Target directory not found: $TargetDir"
}
$targetRoot = (Resolve-Path -LiteralPath $TargetDir).Path.TrimEnd([char[]]@('\', '/'))

$files = @()
$files += Get-ChildItem -Path $targetRoot -Filter *.exe -File -ErrorAction SilentlyContinue
$files += Get-ChildItem -Path $targetRoot -Filter *.dll -File -Recurse -ErrorAction SilentlyContinue
if ($files.Count -eq 0) {
    Write-Output "No .exe/.dll files found under $TargetDir; nothing to sign."
    Write-SignManifest -Path $OutputManifest -Files @() -Root $targetRoot
    exit 0
}

# ---- Resolve the signing certificate (priority: thumbprint > PFX > test cert) ----
$cert = $null
$isSelfSigned = $false
$thumb = Normalize-Thumbprint -Value $CertificateThumbprint

if ($thumb) {
    $cert = Get-Item -LiteralPath ("Cert:\CurrentUser\My\" + $thumb) -ErrorAction SilentlyContinue
    if (-not $cert) {
        $cert = Get-Item -LiteralPath ("Cert:\LocalMachine\My\" + $thumb) -ErrorAction SilentlyContinue
    }
    if (-not $cert) {
        throw "Certificate thumbprint not found in CurrentUser\My or LocalMachine\My: $thumb"
    }
    Write-Output "Using certificate from store (thumbprint): $thumb"
} elseif ($CertificatePath) {
    if (-not (Test-Path -LiteralPath $CertificatePath)) {
        throw "Certificate not found: $CertificatePath"
    }
    # A certificate object is only needed for the Set-AuthenticodeSignature fallback.
    if ($CertificatePassword) {
        try {
            $securePass = ConvertTo-SecureString -String $CertificatePassword -AsPlainText -Force
            $cert = Get-PfxCertificate -FilePath $CertificatePath -Password $securePass -ErrorAction Stop
        } catch {
            Write-Output "Warning: could not load PFX into a certificate object: $($_.Exception.Message)"
        }
    }
} elseif ($GenerateTestCert -and -not $VerifyOnly) {
    $cert = New-SelfSignedCertificate `
        -Type CodeSigningCert `
        -Subject 'CN=PaperStudio Test Signing (SELF-SIGNED - NOT TRUSTED)' `
        -KeyUsage DigitalSignature `
        -FriendlyName 'PaperStudio Test Code Signing' `
        -CertStoreLocation 'Cert:\CurrentUser\My' `
        -NotAfter (Get-Date).AddYears(2)
    $isSelfSigned = $true
    $CertificateThumbprint = $cert.Thumbprint
    $thumb = Normalize-Thumbprint -Value $CertificateThumbprint
    $CertificatePath = Join-Path $env:TEMP 'paperstudio-test-signing.pfx'
    $securePass = ConvertTo-SecureString -String 'PaperStudio-Test-Only' -AsPlainText -Force
    Export-PfxCertificate -Cert $cert -FilePath $CertificatePath -Password $securePass | Out-Null
    $CertificatePassword = 'PaperStudio-Test-Only'
    Write-Output "Generated self-signed test certificate: $CertificatePath"
    Write-Output "THUMBPRINT: $CertificateThumbprint"
    Write-Output "WARNING: self-signed certificate is NOT trusted by Windows SmartScreen/Defender."
}

if ($cert) {
    $isSelfSigned = $isSelfSigned -or (Test-IsSelfSignedCert -Certificate $cert)
}

# ---- No certificate and not verification-only: keep the original skip behaviour ----
if (-not $cert -and -not $CertificatePath -and -not $VerifyOnly) {
    Write-Output "No certificate provided and -GenerateTestCert not set."
    Write-Output "Skipping signing. Provide -CertificatePath (production PFX), -CertificateThumbprint (cert store) or -GenerateTestCert (local test)."
    Write-SignManifest -Path $OutputManifest -Files $files -Root $targetRoot
    exit 0
}

$signtool = Find-SignTool -Explicit $SignToolPath
if ($signtool) { Write-Output "Using signtool: $signtool" }

# ---- VerifyOnly branch ----
if ($VerifyOnly) {
    $bad = @()
    $untrusted = @()
    foreach ($file in $files) {
        $state = Get-SignatureState -File $file
        if (-not $state.signed) {
            $bad += "$($file.Name) [NotSigned]"
        } elseif ($state.status -eq [System.Management.Automation.SignatureStatus]::Valid) {
            continue
        } elseif ($state.selfSigned) {
            $untrusted += $file.Name
        } else {
            $bad += "$($file.Name) [$($state.status)]"
        }
    }
    if ($untrusted.Count -gt 0) {
        Write-Output "Signature present but untrusted (expected for self-signed cert): $($untrusted -join ', ')"
    }
    if ($bad.Count -gt 0) {
        throw "Signature verification failed for: $($bad -join ', ')"
    }
    Write-Output "All $($files.Count) file(s) verified successfully."
    Write-SignManifest -Path $OutputManifest -Files $files -Root $targetRoot
    exit 0
}

# ---- Signing ----
Write-Output "Signing $($files.Count) file(s)..."
foreach ($file in $files) {
    if ($signtool) {
        $signArgs = @('sign')
        if ($DualSign) {
            $signArgs += @('/fd', 'sha1', '/td', 'sha1')
        } else {
            $signArgs += @('/fd', 'sha256', '/td', 'sha256')
        }
        if ($thumb) {
            $signArgs += @('/sha1', $thumb)
        } elseif ($CertificatePath) {
            $signArgs += @('/f', $CertificatePath)
            if ($CertificatePassword) { $signArgs += @('/p', $CertificatePassword) }
        }
        if ($TimestampUrl) { $signArgs += @('/tr', $TimestampUrl) }
        $signArgs += $file.FullName
        & $signtool @signArgs
        if ($LASTEXITCODE -ne 0) {
            throw "Signing failed for $($file.FullName) (exit $LASTEXITCODE)"
        }
        if ($DualSign) {
            $signArgs2 = @('sign', '/fd', 'sha256', '/td', 'sha256', '/as')
            if ($thumb) {
                $signArgs2 += @('/sha1', $thumb)
            } elseif ($CertificatePath) {
                $signArgs2 += @('/f', $CertificatePath)
                if ($CertificatePassword) { $signArgs2 += @('/p', $CertificatePassword) }
            }
            if ($TimestampUrl) { $signArgs2 += @('/tr', $TimestampUrl) }
            $signArgs2 += $file.FullName
            & $signtool @signArgs2
            if ($LASTEXITCODE -ne 0) {
                throw "SHA256 appended signature failed for $($file.FullName) (exit $LASTEXITCODE)"
            }
        }
    } elseif ($cert) {
        if ($DualSign) {
            Write-Output "Warning: -DualSign requires signtool.exe; fallback applies $HashAlgorithm only."
        }
        $signParams = @{
            LiteralPath = $file.FullName
            Certificate = $cert
            HashAlgorithm = $HashAlgorithm
        }
        if ($TimestampUrl) { $signParams.TimestampServer = $TimestampUrl }
        try {
            $result = Set-AuthenticodeSignature @signParams
        } catch {
            throw "Signing failed for $($file.FullName): $($_.Exception.Message)"
        }
        $hasSignature = ($null -ne $result.SignerCertificate)
        if ($result.Status -ne [System.Management.Automation.SignatureStatus]::Valid -and -not ($isSelfSigned -and $hasSignature)) {
            throw "Signing failed for $($file.FullName): $($result.Status) $($result.StatusMessage)"
        }
    } else {
        throw "No signing backend available: install Windows SDK (signtool.exe) or provide a certificate with a private key."
    }
}

# ---- Verify all signatures ----
$bad = @()
$untrusted = @()
foreach ($file in $files) {
    $state = Get-SignatureState -File $file
    if ($state.signed -and $state.status -eq [System.Management.Automation.SignatureStatus]::Valid) {
        continue
    }
    if ($state.signed -and $state.selfSigned) {
        $untrusted += $file.Name
        continue
    }
    $bad += "$($file.Name) [$($state.status)]"
}
if ($untrusted.Count -gt 0) {
    Write-Output "Signature present but untrusted (expected for self-signed cert): $($untrusted -join ', ')"
}
if ($bad.Count -gt 0) {
    throw "Signature verification failed for: $($bad -join ', ')"
}
Write-Output "All $($files.Count) file(s) signed and verified successfully."

if ($isSelfSigned) {
    Write-Output "For production: obtain an OV/EV code signing certificate and re-run with -CertificatePath or -CertificateThumbprint."
}

Write-SignManifest -Path $OutputManifest -Files $files -Root $targetRoot
