<#
.SYNOPSIS
    Builds FVD++ with qmake and MinGW into build\<config>\.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\build.ps1
.EXAMPLE
    powershell -File scripts\build.ps1 -Config debug -QtDir C:\Qt\6.8.3\mingw_64
#>
param(
    [ValidateSet("release", "debug")]
    [string]$Config = "release",
    [string]$QtDir = "C:\Qt\6.8.3\mingw_64",
    [string]$MinGWDir = "C:\Qt\Tools\mingw1310_64",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = Join-Path $root "build\$Config"

foreach ($tool in "$QtDir\bin\qmake.exe", "$MinGWDir\bin\mingw32-make.exe") {
    if (-not (Test-Path $tool)) { throw "Not found: $tool (pass -QtDir / -MinGWDir)" }
}
$env:PATH = "$QtDir\bin;$MinGWDir\bin;$env:PATH"

if ($Clean -and (Test-Path $buildDir)) { Remove-Item -Recurse -Force $buildDir }
New-Item -ItemType Directory -Force $buildDir | Out-Null

Push-Location $buildDir
try {
    & qmake "$root\fvd.pro" "CONFIG+=$Config"
    if ($LASTEXITCODE -ne 0) { throw "qmake failed" }
    & mingw32-make -j $env:NUMBER_OF_PROCESSORS
    if ($LASTEXITCODE -ne 0) { throw "build failed" }
} finally { Pop-Location }

Write-Host "Built: $buildDir\$Config\FVD.exe" -ForegroundColor Cyan
