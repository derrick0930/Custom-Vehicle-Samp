#!/usr/bin/env bash
# Build native open.mp component (dist/omp/cvs.so, 32-bit x86 Linux) using CMake.
# Requires a 32-bit C++17 toolchain on Linux (e.g., g++-multilib or clang with i386 libs) and cmake.
# Usage: ./build-omp-linux.sh [omp|samp|all|clean]
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

TARGET="${1:-omp}"
BUILD_DIR="build/linux32"

if [ "$TARGET" = "clean" ]; then
    rm -rf "$BUILD_DIR" dist/omp/cvs.so dist/cvs.so
    echo "cleaned open.mp Linux build artifacts"
    exit 0
fi

BUILD_OMP="OFF"
BUILD_SAMP="OFF"
case "$TARGET" in
    omp)  BUILD_OMP="ON" ;;
    samp) BUILD_SAMP="ON" ;;
    all)  BUILD_OMP="ON"; BUILD_SAMP="ON" ;;
    *)
        echo "usage: ./build-omp-linux.sh [omp|samp|all|clean]" >&2
        exit 1
        ;;
esac

CMAKE_EXTRA=()
if [ -n "${OMP_SDK_DIR:-}" ]; then
    CMAKE_EXTRA+=("-DOMP_SDK_DIR=${OMP_SDK_DIR}")
fi

cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DCMAKE_CXX_FLAGS="-m32" \
    -DCMAKE_SHARED_LINKER_FLAGS="-m32" \
    -DCVS_BUILD_OMP="$BUILD_OMP" \
    -DCVS_BUILD_SAMP="$BUILD_SAMP" \
    -DCVS_BUILD_CLIENT=OFF \
    "${CMAKE_EXTRA[@]}"

cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 4)"

echo "build complete:"
[ "$BUILD_OMP" = "ON" ] && echo "  open.mp component : dist/omp/cvs.so"
[ "$BUILD_SAMP" = "ON" ] && echo "  SA-MP plugin      : dist/cvs.so"
