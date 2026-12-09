<#
.SYNOPSIS
    Builds FVD++ and its Windows setup wizard (dist\FVD-Setup-<version>.exe).

.DESCRIPTION
    1. Builds FVD.exe with qmake and MinGW (skip with -SkipBuild and -ExePath).
    2. Copies it with the Qt runtime (windeployqt) into a staging folder.
    3. Compiles packaging\windows\fvd.iss with Inno Setup 6.

    Needs Qt 6.7+ for MinGW and Inno Setup 6 (winget install JRSoftware.InnoSetup).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File packaging\windows\build-installer.ps1
.EXAMPLE
    powershell -File packaging\windows\build-installer.ps1 -QtDir C:\Qt\6.8.3\mingw_64 -Version 0.80
#>
param(
    [string]$QtDir = "C:\Qt\6.8.3\mingw_64",
    [string]$MinGWDir = "C:\Qt\Tools\mingw1310_64",
    [string]$Version = "0.79",
    [string]$BuildDir = "",
    [switch]$SkipBuild,
    [string]$ExePath = ""
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
if (-not $BuildDir) { $BuildDir = Join-Path $root "build-installer" }
$stage = Join-Path $BuildDir "stage"
$dist = Join-Path $root "dist"

function Step($text) { Write-Host "==> $text" -ForegroundColor Cyan }

foreach ($tool in "$QtDir\bin\qmake.exe", "$QtDir\bin\windeployqt.exe") {
    if (-not (Test-Path $tool)) { throw "Qt not found: $tool (pass -QtDir)" }
}
$env:PATH = "$QtDir\bin;$MinGWDir\bin;$env:PATH"

# Inno Setup compiler
$iscc = @(
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) {
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) { $iscc = $cmd.Source }
}
if (-not $iscc) { throw "Inno Setup 6 not found. Install it with: winget install JRSoftware.InnoSetup" }

# 1. Build
if (-not $SkipBuild) {
    if (-not (Test-Path "$MinGWDir\bin\mingw32-make.exe")) { throw "MinGW not found: $MinGWDir (pass -MinGWDir)" }
    Step "Building FVD.exe in $BuildDir"
    New-Item -ItemType Directory -Force $BuildDir | Out-Null
    Push-Location $BuildDir
    try {
        & qmake "$root\fvd.pro" "CONFIG+=release"
        if ($LASTEXITCODE -ne 0) { throw "qmake failed" }
        & mingw32-make -j $env:NUMBER_OF_PROCESSORS
        if ($LASTEXITCODE -ne 0) { throw "build failed" }
    } finally { Pop-Location }
    $ExePath = Join-Path $BuildDir "release\FVD.exe"
}
if (-not $ExePath -or -not (Test-Path $ExePath)) { throw "FVD.exe not found (build it, or pass -SkipBuild -ExePath <path>)" }

# 2. Stage FVD.exe with the Qt runtime
Step "Staging $ExePath with the Qt runtime"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item $ExePath $stage
& windeployqt --release --no-translations --compiler-runtime --no-system-d3d-compiler --no-opengl-sw "$stage\FVD.exe"
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

# 3. Setup wizard
Step "Compiling the setup wizard with $iscc"
New-Item -ItemType Directory -Force $dist | Out-Null
& $iscc "/DAppVersion=$Version" "/DStageDir=$stage" "/DOutputDir=$dist" "$PSScriptRoot\fvd.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed" }

$setup = Join-Path $dist "FVD-Setup-$Version.exe"
Step "Done: $setup ($([math]::Round((Get-Item $setup).Length / 1MB, 1)) MB)"
