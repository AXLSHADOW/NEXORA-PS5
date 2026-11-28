# NEXORA Build Guide

## Prerequisites

- Windows 10/11 x64
- Visual Studio 2022 or 2026 with C++ Desktop Development (or MSYS2 UCRT64 GCC)
- CMake 3.20+
- PowerShell 5.1+

## Build Steps

Run the automated build script:
```powershell
.\tools\build.ps1 -Configuration Debug -RunTests -RunApp
```

Or configure manually:
```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\NEXORA.exe
```
