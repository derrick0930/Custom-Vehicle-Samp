#!/usr/bin/env bash
# Build unified 32-bit Linux server binary via CMake:
#   - dist/cvs.so  (SA-MP plugin + open.mp native component)
# Works natively on Linux (g++-multilib / clang) or cross-compiling via Zig.
# Usage: ./build-linux.sh [server|clean]
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

TARGET="${1:-server}"
BUILD_DIR="build/linux32"

if [ "$TARGET" = "clean" ]; then
    rm -rf "$BUILD_DIR" dist/cvs.so
    echo "cleaned Linux build artifacts"
    exit 0
fi

case "$TARGET" in
    all|server|build) ;;
    *)
        echo "usage: ./build-linux.sh [server|clean]" >&2
        exit 1
        ;;
esac

CMAKE_ARGS=(
    -S .
    -B "$BUILD_DIR"
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    -DCVS_BUILD_SERVER=ON
    -DCVS_BUILD_CLIENT=OFF
)

if [ -n "${OMP_SDK_DIR:-}" ]; then
    CMAKE_ARGS+=("-DOMP_SDK_DIR=${OMP_SDK_DIR}")
fi

if [ "$(uname -s)" = "Linux" ] && [ "${USE_ZIG:-0}" != "1" ]; then
    CMAKE_ARGS+=(
        -DCMAKE_CXX_FLAGS="-m32"
        -DCMAKE_SHARED_LINKER_FLAGS="-m32"
    )
elif command -v zig >/dev/null 2>&1; then
    ZIG_TARGET="${ZIG_TARGET:-x86-linux-gnu.2.17}"
    if command -v ninja >/dev/null 2>&1; then
        CMAKE_ARGS+=(-G Ninja)
    elif command -v mingw32-make >/dev/null 2>&1; then
        CMAKE_ARGS+=(-G "MinGW Makefiles")
    fi
    CMAKE_ARGS+=(
        -DCMAKE_SYSTEM_NAME=Linux
        -DCMAKE_SYSTEM_PROCESSOR=x86
        -DCMAKE_C_COMPILER=zig
        -DCMAKE_C_COMPILER_ARG1=cc
        -DCMAKE_CXX_COMPILER=zig
        -DCMAKE_CXX_COMPILER_ARG1=c++
        "-DCMAKE_C_FLAGS=-target ${ZIG_TARGET}"
        "-DCMAKE_CXX_FLAGS=-target ${ZIG_TARGET} -fno-sanitize=undefined"
        "-DCMAKE_SHARED_LINKER_FLAGS=-target ${ZIG_TARGET}"
    )
else
    echo "error: not on Linux and 'zig' not found in PATH" >&2
    exit 1
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 4)"

echo "build complete:"
echo "  Server (SA-MP + open.mp) : dist/cvs.so"
