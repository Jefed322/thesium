param(
    [string]$RepoName = 'thesium',
    [string]$Version = '6.1.0'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -Path $root

function Write-Step([string]$message) {
    Write-Host ''
    Write-Host "== $message ==" -ForegroundColor Cyan
}

function Resolve-Gh {
    $command = Get-Command gh -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $candidates = @(
        "$env:ProgramFiles\GitHub CLI\gh.exe",
        "${env:ProgramFiles(x86)}\GitHub CLI\gh.exe",
        "$env:LOCALAPPDATA\GitHubCLI\gh.exe"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    return $null
}

Write-Step '1/5 Install GitHub CLI if missing'
$gh = Resolve-Gh
if (-not $gh) {
    Write-Host 'GitHub CLI not found. Installing with winget...'
    winget install --id GitHub.cli --source winget --accept-source-agreements --accept-package-agreements
    $gh = Resolve-Gh
}
if (-not $gh) { throw 'GitHub CLI could not be installed. Install it manually from https://cli.github.com' }
Write-Host "gh: $gh"

Write-Step '2/5 GitHub login (browser)'
& $gh auth status 2>&1 | Out-Null
if ($LASTEXITCODE -ne 0) {
    Write-Host 'A browser window will open for GitHub authorization. Please complete it.'
    & $gh auth login --web --git-protocol https
    if ($LASTEXITCODE -ne 0) { throw 'GitHub login failed.' }
}
$owner = (& $gh api user --jq .login).Trim()
if (-not $owner) { throw 'Could not determine GitHub username.' }
Write-Host "GitHub user: $owner"

Write-Step '3/5 Commit local changes and publish the public repository'
$email = "$owner@users.noreply.github.com"
git config user.name $owner
git config user.email $email
if (git status --porcelain) {
    git add -A
    git -c user.name=$owner -c user.email=$email commit -m "Prepare SignPath Foundation application"
}
$remote = git remote get-url origin 2>$null
if (-not $remote) {
    Write-Host "Creating public repository $owner/$RepoName ..."
    & $gh repo create "$owner/$RepoName" --public --source=. --remote=origin --push
    if ($LASTEXITCODE -ne 0) { throw 'Failed to create or push the public repository.' }
} else {
    Write-Host "Using existing remote: $remote"
    git push -u origin HEAD
}
$repositoryUrl = "https://github.com/$owner/$RepoName"
Write-Host "Repository: $repositoryUrl"

Write-Step "4/5 Push release tag v$Version"
$tag = "v$Version"
$existingRemoteTag = git ls-remote --tags origin "refs/tags/$tag"
if (-not $existingRemoteTag) {
    if (-not (git rev-parse -q --verify "refs/tags/$tag")) {
        git tag -a $tag -m "Release $Version"
    }
    git push origin $tag
} else {
    Write-Host "Tag $tag already exists on origin; skipping."
}

Write-Step '5/5 Open SignPath application with answers in clipboard'
$formPath = Join-Path $root 'docs\SIGNPATH_APPLICATION_FORM.txt'
$answers = Get-Content -Raw -LiteralPath $formPath -Encoding UTF8
$answers = $answers.Replace('OWNER/REPONAME', "$owner/$RepoName")
Set-Clipboard -Value $answers
Start-Process 'https://signpath.org/apply'
Write-Host 'The application page is opening; the prepared answers are in your clipboard.'
Write-Host ''
Write-Host 'Human steps still required on the web page:' -ForegroundColor Yellow
Write-Host '  1. Paste the matching answer into each field.' -ForegroundColor Yellow
Write-Host '  2. Tick the required Code of Conduct checkbox.' -ForegroundColor Yellow
Write-Host '  3. Complete the reCAPTCHA.' -ForegroundColor Yellow
Write-Host '  4. Tick the required personal-data consent checkbox.' -ForegroundColor Yellow
Write-Host '  5. Click Submit.' -ForegroundColor Yellow
Write-Host ''
Write-Host "After approval, add secrets SIGNPATH_API_TOKEN, SIGNPATH_ORGANIZATION_ID," -ForegroundColor Yellow
Write-Host "SIGNPATH_PROJECT_SLUG and SIGNPATH_SIGNING_POLICY_SLUG to the repository." -ForegroundColor Yellow
Write-Host 'DONE (local steps).'
