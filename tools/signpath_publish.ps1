param(
    [Parameter(Mandatory = $true)][string]$Owner,
    [string]$RepoName = 'thesium',
    [string]$GitUserName = '',
    [string]$GitEmail = ''
)

$ErrorActionPreference = 'Stop'
Set-Location -Path (Split-Path -Parent $PSScriptRoot)

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    throw 'GitHub CLI not found. Install it first: winget install --id GitHub.cli'
}

$auth = gh auth status 2>&1
if ($LASTEXITCODE -ne 0) {
    throw 'GitHub CLI is not authenticated. Run: gh auth login --web'
}

if ($GitUserName) { git config user.name $GitUserName }
if ($GitEmail) { git config user.email $GitEmail }

git config user.name
git config user.email

$remote = git remote get-url origin 2>$null
if (-not $remote) {
    gh repo create "$Owner/$RepoName" --public --source=. --remote=origin --push
} else {
    Write-Host "Remote already exists: $remote"
    git push -u origin HEAD
}

Write-Host ''
Write-Host 'Next steps:'
Write-Host '1. Open https://github.com/<owner>/<repo> and confirm the source is public.'
Write-Host '2. Create a v6.1.3 tag and push it to trigger .github/workflows/release-signpath.yml.'
Write-Host '3. Apply at https://signpath.org/apply using docs/SIGNPATH_APPLICATION.md.'
Write-Host '4. The application form has a reCAPTCHA; it must be submitted by a human.'
