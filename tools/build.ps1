param(
    [string]$Configuration = "Debug",
    [switch]$RunTests = $true,
    [switch]$RunApp = $false
)

$ErrorActionPreference = "Stop"

# Auto-detect CMake if not in PATH
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    $candidatePaths = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\CMake\bin",
        "C:\msys64\ucrt64\bin"
    )
    foreach ($cand in $candidatePaths) {
        if (Test-Path (Join-Path $cand "cmake.exe")) {
            $env:PATH = "$cand;$env:PATH"
            Write-Host "[NEXORA Build] Added CMake to PATH from $cand" -ForegroundColor Cyan
            break
        }
    }
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw "CMake was not found on this system. Please install CMake or Visual Studio C++ tools."
}

$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = Join-Path $projectRoot "build"

Write-Host "=== Building NEXORA ($Configuration) ===" -ForegroundColor Cyan
cmake -S $projectRoot -B $buildDir -DCMAKE_BUILD_TYPE=$Configuration
if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed." }

cmake --build $buildDir --config $Configuration
if ($LASTEXITCODE -ne 0) { throw "Build compilation failed." }

Write-Host "=== Build Completed Successfully ===" -ForegroundColor Green

if ($RunTests) {
    Write-Host "`n=== Running NEXORA Unit Test Suite ===" -ForegroundColor Cyan
    $testExe = Join-Path $buildDir "$Configuration\nexora_tests.exe"
    if (-not (Test-Path $testExe)) {
        $testExe = Join-Path $buildDir "nexora_tests.exe"
    }
    if (Test-Path $testExe) {
        & $testExe
        if ($LASTEXITCODE -ne 0) { throw "Tests failed." }
    } else {
        ctest --test-dir $buildDir -C $Configuration --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw "CTest failed." }
    }
}

if ($RunApp) {
    Write-Host "`n=== Launching NEXORA.exe ===" -ForegroundColor Cyan
    $appExe = Join-Path $buildDir "$Configuration\NEXORA.exe"
    if (-not (Test-Path $appExe)) {
        $appExe = Join-Path $buildDir "NEXORA.exe"
    }
    if (Test-Path $appExe) {
        & $appExe
    } else {
        throw "NEXORA.exe not found at $appExe"
    }
}
