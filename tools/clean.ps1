param()

$ErrorActionPreference = "Stop"
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = Join-Path $projectRoot "build"

Write-Host "=== Cleaning NEXORA Build Artifacts ===" -ForegroundColor Yellow
if (Test-Path $buildDir) {
    Remove-Item -Recurse -Force $buildDir
    Write-Host "Removed build directory: $buildDir" -ForegroundColor Green
} else {
    Write-Host "No build directory found." -ForegroundColor DarkGray
}
