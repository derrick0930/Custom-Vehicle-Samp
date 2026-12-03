#!/usr/bin/env bash
# Build cvs.dll (server plugin) and vehskin.asi (client plugin) for Windows.
# Run from Git Bash or an MSYS2 shell. Needs clang++ with the i686 MinGW-w64 runtime.
# Usage: ./build-windows.sh [all|server|client|clean]
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

CXX="${CXX:-clang++}"
WIN_TARGET="i686-w64-windows-gnu"
DIST="dist"

if ! command -v "$CXX" >/dev/null 2>&1; then
    echo "error: '$CXX' not found in PATH" >&2
    exit 1
fi

build_server() {
    echo "[server] building $DIST/cvs.dll"
    "$CXX" --target="$WIN_TARGET" -shared -std=c++17 -O2 \
        -static -static-libgcc -static-libstdc++ -I. \
        server/main.cpp server/sdk/amxplugin.cpp \
        -Wl,--kill-at \
        -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic \
        -lws2_32 \
        -o "$DIST/cvs.dll"
    echo "[server] done"
}

build_client() {
    echo "[client] building $DIST/vehskin.asi"
    "$CXX" --target="$WIN_TARGET" -shared -std=c++17 -O2 \
        -static -static-libgcc -static-libstdc++ \
        -fno-exceptions -fno-rtti -fno-threadsafe-statics \
        client/main.cpp \
        -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic \
        -lwinhttp -luser32 -lgdi32 -lcomctl32 -ld3d9 -lgdiplus \
        -o "$DIST/vehskin.asi"
    echo "[client] done"
}

case "${1:-all}" in
    all)
        mkdir -p "$DIST"
        build_server
        build_client
        echo "build complete: $DIST/cvs.dll, $DIST/vehskin.asi"
        ;;
    server)
        mkdir -p "$DIST"
        build_server
        ;;
    client)
        mkdir -p "$DIST"
        build_client
        ;;
    clean)
        rm -f "$DIST/cvs.dll" "$DIST/vehskin.asi"
        echo "cleaned $DIST/cvs.dll and $DIST/vehskin.asi"
        ;;
    *)
        echo "usage: ./build-windows.sh [all|server|client|clean]" >&2
        exit 1
        ;;
esac
