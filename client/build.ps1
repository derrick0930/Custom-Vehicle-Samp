$ErrorActionPreference = "Stop"
Set-Location -Path $PSScriptRoot
clang++ --target=i686-w64-windows-gnu -shared -std=c++17 -O2 `
  -static -static-libgcc -static-libstdc++ `
  -fno-exceptions -fno-rtti -fno-threadsafe-statics `
  .\main.cpp `
  -lwinhttp -lws2_32 -luser32 -lgdi32 -lcomctl32 -ld3d9 -lgdiplus `
  -o .\vehskin.asi
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
