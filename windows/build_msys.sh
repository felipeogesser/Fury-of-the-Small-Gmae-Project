#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

PACKAGES="make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_ttf mingw-w64-ucrt-x86_64-SDL2_image mingw-w64-ucrt-x86_64-SDL2_mixer"

if [ "${MSYSTEM:-}" != "UCRT64" ]; then
    echo "error: this script must run in the MSYS2 UCRT64 environment" >&2
    exit 1
fi

pacman -S --needed --noconfirm $PACKAGES

pkg-config --exists sdl2 SDL2_ttf SDL2_image SDL2_mixer || { echo "error: SDL2 packages not found by pkg-config" >&2; exit 1; }

make release -j"$(nproc)"

ldd game.exe | awk '/\/ucrt64\// {print $3}' | sort -u | xargs -r cp -u -t .
