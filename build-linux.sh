#!/usr/bin/env bash
# Build cvs.so (SA-MP Linux server plugin, 32-bit) using Zig as the compiler.
# Usage: ./build-linux.sh [build|clean]
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

# Zig is a two-word command ("zig c++"), so keep it as an array.
ZIG="${ZIG:-zig}"
# 32-bit x86 Linux, glibc 2.17 as the minimum, so it also runs on old distros
# (the SA-MP server is a 32-bit binary built against old glibc).
TARGET="${TARGET:-x86-linux-gnu.2.17}"
DIST="dist"

if ! command -v "$ZIG" >/dev/null 2>&1; then
    echo "error: '$ZIG' not found in PATH (install Zig from https://ziglang.org/download/)" >&2
    exit 1
fi

build_linux() {
    echo "[linux] building $DIST/cvs.so with zig $("$ZIG" version) -> $TARGET"
    "$ZIG" c++ -target "$TARGET" -shared -fPIC -fvisibility=hidden \
        -std=c++17 -O2 -DLINUX \
        -fno-sanitize=undefined \
        -I. \
        server/main.cpp server/sdk/amxplugin.cpp \
        -lpthread -ldl \
        -o "$DIST/cvs.so"
    echo "[linux] done"
}

case "${1:-build}" in
    build|all|linux)
        mkdir -p "$DIST"
        build_linux
        echo "build complete: $DIST/cvs.so"
        ;;
    clean)
        rm -f "$DIST/cvs.so"
        echo "cleaned $DIST/cvs.so"
        ;;
    *)
        echo "usage: ./build-linux.sh [build|clean]" >&2
        exit 1
        ;;
esac
