param(
    [string]$Repo = "G:\2026-11-27-16-46-32",
    [string]$QtRoot = "G:\Qt",
    [string]$QtVersion = "6.8.3",
    [string]$QtArch = "win64_mingw",
    [string]$BuildDir = "build-verify",
    [switch]$SkipInstall,
    [switch]$SkipE2E
)

$ErrorActionPreference = "Stop"

function Write-Step($message) {
    Write-Host ""
    Write-Host "==> $message"
}

$python = "python"
$scripts = & $python -c "import sysconfig; print(sysconfig.get_path('scripts'))"
if (-not $scripts -or -not (Test-Path $scripts)) {
    throw "Cannot locate Python Scripts directory."
}

if (-not $SkipInstall) {
    Write-Step "Installing build tools (cmake 3.31.10 / ninja / aqtinstall)"
    & $python -m pip install --disable-pip-version-check "cmake==3.31.10" "ninja==1.11.1.4" "aqtinstall==3.3.0"
    if ($LASTEXITCODE -ne 0) { throw "pip install failed." }

    Write-Step "Installing Qt $QtVersion ($QtArch) with qtpdf and qtwebsockets"
    & $python -m aqt install-qt windows desktop $QtVersion $QtArch -O $QtRoot -m qtpdf qtwebsockets
    if ($LASTEXITCODE -ne 0) { throw "Qt SDK install failed." }

    Write-Step "Installing MinGW 13.1.0 toolchain"
    & $python -m aqt install-tool windows desktop tools_mingw1310 -O $QtRoot
    if ($LASTEXITCODE -ne 0) { throw "MinGW install failed." }
}

$qtBin = Join-Path $QtRoot "$QtVersion\mingw_64\bin"
$mingwBin = Join-Path $QtRoot "Tools\mingw1310_64\bin"
$cmake = Join-Path $scripts "cmake.exe"
$ctest = Join-Path $scripts "ctest.exe"
foreach ($required in @($qtBin, $mingwBin, $cmake, $ctest)) {
    if (-not (Test-Path $required)) { throw "Missing required path: $required" }
}
$env:PATH = "$qtBin;$mingwBin;$scripts;$env:PATH"

$buildPath = Join-Path $Repo $BuildDir
Write-Step "Configuring CMake build: $buildPath"
& $cmake -S $Repo -B $buildPath -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    "-DCMAKE_MAKE_PROGRAM=$scripts\ninja.exe" `
    "-DCMAKE_CXX_COMPILER=$mingwBin\g++.exe" `
    "-DCMAKE_PREFIX_PATH=$QtRoot\$QtVersion\mingw_64"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

Write-Step "Building all targets"
& $cmake --build $buildPath --parallel 8
if ($LASTEXITCODE -ne 0) { throw "Build failed." }

Write-Step "Running ctest"
if ($SkipE2E) {
    & $ctest --test-dir $buildPath -E paper_write_e2e --output-on-failure
} else {
    & $ctest --test-dir $buildPath --output-on-failure
}
if ($LASTEXITCODE -ne 0) { throw "ctest failed." }

Write-Step "All build and test steps succeeded."
