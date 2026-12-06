# Build native open.mp component (dist/omp/cvs.dll), legacy SA-MP plugin (dist/cvs.dll),
# and optionally the client ASI (dist/vehskin.asi) on Windows using CMake + MSVC (32-bit x86).
# Usage: .\build-omp-windows.ps1 [-Target omp|samp|client|all|clean] [-Config Release|Debug] [-OmpSdkDir <path>]
param(
    [ValidateSet("omp", "samp", "client", "all", "clean")]
    [string]$Target = "omp",
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [string]$OmpSdkDir = ""
)

$ErrorActionPreference = "Stop"
Set-Location -Path $PSScriptRoot

$BuildDir = Join-Path $PSScriptRoot "build\win32"

if ($Target -eq "clean") {
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
    Remove-Item -Force -ErrorAction SilentlyContinue "dist\omp\cvs.dll", "dist\cvs.dll", "dist\vehskin.asi"
    Write-Host "Cleaned build artifacts."
    exit 0
}

$cmakeArgs = @(
    "-S", ".",
    "-B", $BuildDir,
    "-A", "Win32",
    "-DCMAKE_POLICY_VERSION_MINIMUM=3.5",
    "-DCVS_BUILD_OMP=$(if ($Target -eq 'omp' -or $Target -eq 'all') { 'ON' } else { 'OFF' })",
    "-DCVS_BUILD_SAMP=$(if ($Target -eq 'samp' -or $Target -eq 'all') { 'ON' } else { 'OFF' })",
    "-DCVS_BUILD_CLIENT=$(if ($Target -eq 'client' -or $Target -eq 'all') { 'ON' } else { 'OFF' })"
)

if ($OmpSdkDir -ne "") {
    $cmakeArgs += "-DOMP_SDK_DIR=$OmpSdkDir"
}

Write-Host "[cmake] configuring 32-bit Windows build ($Target)..."
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[cmake] building ($Config)..."
& cmake --build $BuildDir --config $Config
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Build complete!"
if ($Target -eq "omp" -or $Target -eq "all") { Write-Host "  open.mp component : dist\omp\cvs.dll" }
if ($Target -eq "samp" -or $Target -eq "all") { Write-Host "  SA-MP plugin      : dist\cvs.dll" }
if ($Target -eq "client" -or $Target -eq "all") { Write-Host "  Client ASI        : dist\vehskin.asi" }
