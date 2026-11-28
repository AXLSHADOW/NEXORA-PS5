param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = Join-Path $projectRoot "build"
$distDir = Join-Path $projectRoot "dist"

Write-Host "=== Packaging NEXORA ($Configuration) ===" -ForegroundColor Cyan

# Ensure build exists
& (Join-Path $PSScriptRoot "build.ps1") -Configuration $Configuration -RunTests

$appExe = Join-Path $buildDir "$Configuration\NEXORA.exe"
if (-not (Test-Path $appExe)) {
    $appExe = Join-Path $buildDir "NEXORA.exe"
}

if (-not (Test-Path $appExe)) {
    throw "Executable NEXORA.exe not found for packaging."
}

if (Test-Path $distDir) {
    Remove-Item -Recurse -Force $distDir
}
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

Copy-Item $appExe (Join-Path $distDir "NEXORA.exe")
Copy-Item (Join-Path $projectRoot "README.md") (Join-Path $distDir "README.md")
Copy-Item (Join-Path $projectRoot "LICENSE") (Join-Path $distDir "LICENSE")

Write-Host "Package successfully created at: $distDir" -ForegroundColor Green
Get-ChildItem $distDir | Select-Object Name, Length
