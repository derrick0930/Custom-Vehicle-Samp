#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

CXX="${CXX:-clang++}"
TARGET="i686-w64-windows-gnu"
DIST="dist"

if ! command -v "$CXX" >/dev/null 2>&1; then
    echo "error: '$CXX' not found in PATH" >&2
    exit 1
fi

build_server() {
    echo "[server] building $DIST/cvs.dll"
    "$CXX" --target="$TARGET" -shared -std=c++17 -O2 \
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
    "$CXX" --target="$TARGET" -shared -std=c++17 -O2 \
        -static -static-libgcc -static-libstdc++ \
        -fno-exceptions -fno-rtti -fno-threadsafe-statics \
        client/main.cpp \
        -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic \
        -lwinhttp -luser32 -lgdi32 -lcomctl32 \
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
        echo "cleaned $DIST"
        ;;
    *)
        echo "usage: ./build.sh [all|server|client|clean]" >&2
        exit 1
        ;;
esac
