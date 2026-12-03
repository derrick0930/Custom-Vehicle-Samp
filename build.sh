#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

CXX="${CXX:-clang++}"
WIN_TARGET="i686-w64-windows-gnu"
LINUX_TARGET="i686-linux-gnu"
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
        -lwinhttp -luser32 -lgdi32 -lcomctl32 \
        -o "$DIST/vehskin.asi"
    echo "[client] done"
}

build_linux() {
    echo "[linux] building $DIST/cvs.so"
    "$CXX" --target="$LINUX_TARGET" -m32 -shared -fPIC -fvisibility=hidden \
        -std=c++17 -O2 -DLINUX -static-libgcc -static-libstdc++ -I. \
        server/main.cpp server/sdk/amxplugin.cpp \
        -lpthread -ldl \
        -o "$DIST/cvs.so"
    echo "[linux] done"
}

case "${1:-all}" in
    all)
        mkdir -p "$DIST"
        if [ "$(uname -s)" = "Linux" ]; then
            build_linux
            echo "build complete: $DIST/cvs.so (client plugin is Windows only, run on Windows)"
        else
            build_server
            build_client
            echo "build complete: $DIST/cvs.dll, $DIST/vehskin.asi"
        fi
        ;;
    server)
        mkdir -p "$DIST"
        build_server
        ;;
    client)
        mkdir -p "$DIST"
        build_client
        ;;
    linux)
        mkdir -p "$DIST"
        build_linux
        ;;
    clean)
        rm -f "$DIST/cvs.dll" "$DIST/vehskin.asi" "$DIST/cvs.so"
        echo "cleaned $DIST"
        ;;
    *)
        echo "usage: ./build.sh [all|server|client|linux|clean]" >&2
        exit 1
        ;;
esac
