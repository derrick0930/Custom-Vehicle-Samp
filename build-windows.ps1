# Build unified 32-bit Windows binaries via CMake + MSVC:
#   - dist\cvs.dll      (SA-MP plugin + open.mp native component)
#   - dist\vehskin.asi  (GTA:SA client ASI)
# Usage: .\build-omp-windows.ps1 [-Target all|server|client|clean] [-Config Release|Debug] [-OmpSdkDir <path>]
param(
    [ValidateSet("all", "server", "client", "clean")]
    [string]$Target = "all",
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [string]$OmpSdkDir = ""
)

$ErrorActionPreference = "Stop"
Set-Location -Path $PSScriptRoot

$BuildDir = Join-Path $PSScriptRoot "build\win32"

if ($Target -eq "clean") {
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
    Remove-Item -Force -ErrorAction SilentlyContinue "dist\cvs.dll", "dist\vehskin.asi"
    Write-Host "Cleaned build artifacts."
    exit 0
}

$cmakeArgs = @(
    "-S", ".",
    "-B", $BuildDir,
    "-A", "Win32",
    "-DCMAKE_POLICY_VERSION_MINIMUM=3.5",
    "-DCVS_BUILD_SERVER=$(if ($Target -eq 'server' -or $Target -eq 'all') { 'ON' } else { 'OFF' })",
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
if ($Target -eq "server" -or $Target -eq "all") { Write-Host "  Server (SA-MP + open.mp) : dist\cvs.dll" }
if ($Target -eq "client" -or $Target -eq "all") { Write-Host "  Client ASI               : dist\vehskin.asi" }
