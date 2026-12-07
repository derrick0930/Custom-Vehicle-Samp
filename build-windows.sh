#!/usr/bin/env bash
# Build Windows binaries via CMake:
#   - dist/cvs.dll      (unified SA-MP plugin + open.mp native component)
#   - dist/vehskin.asi  (GTA:SA client ASI)
# Usage: ./build-windows.sh [all|server|client|clean]
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

TARGET="${1:-all}"
BUILD_DIR="build/win32"

if [ "$TARGET" = "clean" ]; then
    rm -rf "$BUILD_DIR" dist/cvs.dll dist/vehskin.asi
    echo "cleaned Windows build artifacts"
    exit 0
fi

BUILD_SERVER="OFF"
BUILD_CLIENT="OFF"
case "$TARGET" in
    all)    BUILD_SERVER="ON"; BUILD_CLIENT="ON" ;;
    server) BUILD_SERVER="ON" ;;
    client) BUILD_CLIENT="ON" ;;
    *)
        echo "usage: ./build-windows.sh [all|server|client|clean]" >&2
        exit 1
        ;;
esac

CMAKE_ARGS=(
    -S .
    -B "$BUILD_DIR"
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    -DCVS_BUILD_SERVER="$BUILD_SERVER"
    -DCVS_BUILD_CLIENT="$BUILD_CLIENT"
)

if [ -n "${OMP_SDK_DIR:-}" ]; then
    CMAKE_ARGS+=("-DOMP_SDK_DIR=${OMP_SDK_DIR}")
fi

VSWHERE="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
USE_MSVC=0
if [ -z "${CXX:-}" ] && [ -f "$VSWHERE" ] && [ -n "$("$VSWHERE" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>/dev/null || true)" ]; then
    USE_MSVC=1
fi

if [ "$USE_MSVC" = "1" ]; then
    CMAKE_ARGS+=(-A Win32)
else
    CMAKE_ARGS+=(-DCMAKE_BUILD_TYPE=Release)
    if command -v ninja >/dev/null 2>&1; then
        CMAKE_ARGS+=(-G Ninja)
    elif command -v mingw32-make >/dev/null 2>&1; then
        CMAKE_ARGS+=(-G "MinGW Makefiles")
    fi

    if [ -n "${CXX:-}" ]; then
        CMAKE_ARGS+=("-DCMAKE_CXX_COMPILER=${CXX}")
    elif command -v i686-w64-mingw32-clang++ >/dev/null 2>&1; then
        CMAKE_ARGS+=(-DCMAKE_CXX_COMPILER=i686-w64-mingw32-clang++)
        if command -v i686-w64-mingw32-clang >/dev/null 2>&1; then
            CMAKE_ARGS+=(-DCMAKE_C_COMPILER=i686-w64-mingw32-clang)
        fi
    elif command -v i686-w64-mingw32-g++ >/dev/null 2>&1; then
        CMAKE_ARGS+=(-DCMAKE_CXX_COMPILER=i686-w64-mingw32-g++)
        if command -v i686-w64-mingw32-gcc >/dev/null 2>&1; then
            CMAKE_ARGS+=(-DCMAKE_C_COMPILER=i686-w64-mingw32-gcc)
        fi
    elif command -v clang++ >/dev/null 2>&1; then
        CMAKE_ARGS+=(
            -DCMAKE_CXX_COMPILER=clang++
            "-DCMAKE_CXX_FLAGS=--target=i686-w64-windows-gnu"
            "-DCMAKE_SHARED_LINKER_FLAGS=--target=i686-w64-windows-gnu"
        )
    fi
fi

cmake "${CMAKE_ARGS[@]}"
if [ "$USE_MSVC" = "1" ]; then
    cmake --build "$BUILD_DIR" --config Release -j"$(nproc 2>/dev/null || echo 4)"
else
    cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 4)"
fi

echo "build complete:"
[ "$BUILD_SERVER" = "ON" ] && echo "  Server (SA-MP + open.mp) : dist/cvs.dll"
[ "$BUILD_CLIENT" = "ON" ] && echo "  Client ASI               : dist/vehskin.asi"
